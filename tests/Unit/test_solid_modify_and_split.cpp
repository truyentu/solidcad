// tests/Unit/test_solid_modify_and_split.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <gp_Pnt.hxx>

#include <QCoreApplication>
#include <QTemporaryDir>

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
    return props.Mass();
}

gp_Pnt shapeCentroid(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return props.CentreOfMass();
}

Model::ExtrudeFeature* addBoxExtrude(Model::PartDocument& doc,
                                     double x0, double y0,
                                     double w, double h, double depth)
{
    Model::Sketch* sk = doc.addSketch(Geometry::Plane::XY());
    auto* p1 = sk->addPoint(x0, y0);
    auto* p2 = sk->addPoint(x0 + w, y0);
    auto* p3 = sk->addPoint(x0 + w, y0 + h);
    auto* p4 = sk->addPoint(x0, y0 + h);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p4);
    sk->addLine(p4, p1);
    assert(sk->isClosed());

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(depth);
    Model::ExtrudeFeature* ptr = ext.get();
    doc.addFeature(std::move(ext));
    return ptr;
}

void testOffsetFaceFeature()
{
    std::cout << "[Test 1] OffsetFaceFeature (+5 mm push -> 18000 mm^3, -3 mm pull -> 8400 mm^3)..." << std::endl;

    // 1a. Push top face of 40x30x10 box by +5 mm
    {
        Model::PartDocument doc;
        auto* box = addBoxExtrude(doc, 0.0, 0.0, 40.0, 30.0, 10.0);
        doc.recompute();
        assert(box->isValid());

        const int topFaceIdx = Model::OffsetFaceFeature::findFaceIndexByNormal(box->shape(), 0.0, 0.0, 1.0);
        assert(topFaceIdx >= 0);

        auto push = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
        push->setTargetBody(box); push->setFaceIndex(topFaceIdx); push->setOffsetMm(5.0);
        auto* pushPtr = push.get();
        doc.addFeature(std::move(push)); doc.recompute();

        assert(pushPtr->isValid() && BRepCheck_Analyzer(pushPtr->shape()).IsValid() == Standard_True);
        assert(doc.bodyRegistry().activeCount() == 1 && doc.bodyRegistry().consumedCount() == 1);

        const double vol = shapeVolume(pushPtr->shape());
        const double expected = 40.0 * 30.0 * 15.0;
        const double relErr = std::abs(vol - expected) / expected;
        std::cout << "  [Push +5] vol=" << vol << " expected=" << expected << " relErr=" << relErr << std::endl;
        assert(relErr < 1e-5);
    }

    // 1b. Pull top face of 40x30x10 box by -3 mm
    {
        Model::PartDocument doc;
        auto* box = addBoxExtrude(doc, 0.0, 0.0, 40.0, 30.0, 10.0);
        doc.recompute();

        const int topFaceIdx = Model::OffsetFaceFeature::findFaceIndexByNormal(box->shape(), 0.0, 0.0, 1.0);
        assert(topFaceIdx >= 0);

        auto pull = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
        pull->setTargetBody(box); pull->setFaceIndex(topFaceIdx); pull->setOffsetMm(-3.0);
        auto* pullPtr = pull.get();
        doc.addFeature(std::move(pull)); doc.recompute();

        assert(pullPtr->isValid() && BRepCheck_Analyzer(pullPtr->shape()).IsValid() == Standard_True);
        assert(doc.bodyRegistry().activeCount() == 1 && doc.bodyRegistry().consumedCount() == 1);

        const double vol = shapeVolume(pullPtr->shape());
        const double expected = 40.0 * 30.0 * 7.0;
        assert(std::abs(vol - expected) / expected < 1e-5);

        Model::OffsetFaceFeature bad(999);
        bad.setTargetBody(box); bad.setFaceIndex(topFaceIdx); bad.setOffsetMm(0.0);
        assert(!bad.recompute());
    }
}

void testShellFeature()
{
    std::cout << "[Test 2] ShellFeature (40x40x30 hollow box, wall=3 mm -> 16788 mm^3)..." << std::endl;
    Model::PartDocument doc;
    auto* box = addBoxExtrude(doc, 0.0, 0.0, 40.0, 40.0, 30.0);
    doc.recompute();

    const int topFaceIdx = Model::OffsetFaceFeature::findFaceIndexByNormal(box->shape(), 0.0, 0.0, 1.0);
    assert(topFaceIdx >= 0);

    auto shell = std::make_unique<Model::ShellFeature>(doc.nextObjectId());
    shell->setTargetBody(box); shell->setWallThicknessMm(3.0);
    shell->setOpenFaceIndices({topFaceIdx}); shell->setOutward(false);
    auto* shellPtr = shell.get();
    doc.addFeature(std::move(shell)); doc.recompute();

    assert(shellPtr->isValid() && BRepCheck_Analyzer(shellPtr->shape()).IsValid() == Standard_True);
    assert(doc.bodyRegistry().activeCount() == 1 && doc.bodyRegistry().consumedCount() == 1);

    const double vol = shapeVolume(shellPtr->shape());
    const double expected = 40.0 * 40.0 * 30.0 - 34.0 * 34.0 * 27.0; // 16788 mm^3
    assert(std::abs(vol - expected) / expected < 1e-4);

    Model::ShellFeature autoShell(doc.nextObjectId());
    autoShell.setTargetBody(box); autoShell.setWallThicknessMm(3.0);
    assert(autoShell.recompute());
    assert(std::abs(shapeVolume(autoShell.shape()) - expected) / expected < 1e-4);
}

void testSplitBodyFeature()
{
    std::cout << "[Test 3] SplitBodyFeature (60x40x20 block at X=0, gap=2.0 mm & 0.0 mm)..." << std::endl;

    // 3a. With 2.0 mm clamp gap -> 2 active bodies, 23200 mm^3 each
    {
        Model::PartDocument doc;
        auto* block = addBoxExtrude(doc, -30.0, -20.0, 60.0, 40.0, 20.0);

        auto split = std::make_unique<Model::SplitBodyFeature>(doc.nextObjectId());
        split->setTargetBody(block);
        split->setSplitPlane(Geometry::Plane::YZ()); // X = 0
        split->setClampGapMm(2.0);
        auto* splitPtr = split.get();
        doc.addFeature(std::move(split));
        doc.recompute();

        assert(splitPtr->isValid());
        assert(splitPtr->resultBodies().size() == 2);
        assert(doc.bodyRegistry().activeCount() == 2);
        assert(doc.bodyRegistry().consumedCount() == 1);

        const auto active = doc.bodyRegistry().activeBodies();
        assert(active.size() == 2);
        double sumVol = 0.0;
        for (const auto& body : active) {
            assert(BRepCheck_Analyzer(body.shape).IsValid() == Standard_True);
            const double v = shapeVolume(body.shape);
            assert(std::abs(v - 23200.0) / 23200.0 < 1e-4);
            sumVol += v;
        }
        std::cout << "  [Split gap=2.0] active=" << active.size() << " sumVol=" << sumVol << " mm^3" << std::endl;
        assert(std::abs(sumVol - 46400.0) / 46400.0 < 1e-4);

        // Negative: plane outside body (including far plane at distance ~extent) fails with ZERO phantom sliver
        Model::SplitBodyFeature miss(doc.nextObjectId());
        miss.setTargetBody(block);
        miss.setSplitPlane(Geometry::Plane(Geometry::Point3(100.0, 0.0, 0.0), Geometry::Vector3::unitX()));
        assert(!miss.recompute() && !miss.isValid() && miss.resultBodies().empty());

        Model::SplitBodyFeature farMiss(doc.nextObjectId());
        farMiss.setTargetBody(block);
        farMiss.setSplitPlane(Geometry::Plane(Geometry::Point3(175.0, 0.0, 0.0), Geometry::Vector3::unitX()));
        farMiss.setClampGapMm(2.0);
        assert(!farMiss.recompute() && !farMiss.isValid() && farMiss.resultBodies().empty());
    }

    // 3b. With 0.0 mm gap -> 2 active bodies, 24000 mm^3 each
    {
        Model::PartDocument doc;
        auto* block = addBoxExtrude(doc, -30.0, -20.0, 60.0, 40.0, 20.0);
        auto split = std::make_unique<Model::SplitBodyFeature>(doc.nextObjectId());
        split->setTargetBody(block);
        split->setSplitPlane(Geometry::Plane::YZ());
        split->setClampGapMm(0.0);
        doc.addFeature(std::move(split));
        doc.recompute();

        assert(doc.bodyRegistry().activeCount() == 2);
        for (const auto& body : doc.bodyRegistry().activeBodies()) {
            assert(BRepCheck_Analyzer(body.shape).IsValid() == Standard_True);
            assert(std::abs(shapeVolume(body.shape) - 24000.0) / 24000.0 < 1e-4);
        }
    }
}

void testPattern3DFeature()
{
    std::cout << "[Test 4] Pattern3DFeature (Mirror, Linear x3, Circular x4 separate & fused)..." << std::endl;

    // 4a. Mirror across X = 50 -> positive volume & valid B-Rep
    {
        Model::PartDocument doc;
        auto* box = addBoxExtrude(doc, 0.0, 0.0, 20.0, 20.0, 10.0);
        auto mir = std::make_unique<Model::Pattern3DFeature>(doc.nextObjectId());
        mir->setTargetBody(box); mir->setMode(Model::Pattern3DMode::Mirror);
        mir->setMirrorPlane(Geometry::Plane(Geometry::Point3(50.0, 0.0, 0.0), Geometry::Vector3::unitX()));
        mir->setFuseWithParent(false);
        auto* mirPtr = mir.get();
        doc.addFeature(std::move(mir)); doc.recompute();

        assert(mirPtr->isValid() && doc.bodyRegistry().activeCount() == 2 && doc.bodyRegistry().consumedCount() == 0);
        const TopoDS_Shape& mirroredShape = mirPtr->resultBodies().front();
        assert(BRepCheck_Analyzer(mirroredShape).IsValid() == Standard_True && shapeVolume(mirroredShape) > 3999.0);
        const gp_Pnt cg = shapeCentroid(mirroredShape);
        assert(std::abs(cg.X() - 90.0) < 1e-4 && std::abs(cg.Y() - 10.0) < 1e-4 && std::abs(cg.Z() - 5.0) < 1e-4);
    }

    // 4b. Linear count=3, spacing=30 -> 3 active bodies
    {
        Model::PartDocument doc;
        auto* cube = addBoxExtrude(doc, 0.0, 0.0, 10.0, 10.0, 10.0);
        auto lin = std::make_unique<Model::Pattern3DFeature>(doc.nextObjectId());
        lin->setTargetBody(cube); lin->setMode(Model::Pattern3DMode::Linear);
        lin->setLinearDirection(Geometry::Vector3::unitX()); lin->setLinearSpacingMm(30.0);
        lin->setCount(3); lin->setFuseWithParent(false);
        doc.addFeature(std::move(lin)); doc.recompute();

        assert(doc.bodyRegistry().activeCount() == 3 && doc.bodyRegistry().consumedCount() == 0);
        double totalVol = 0.0;
        for (const auto& b : doc.bodyRegistry().activeBodies()) {
            assert(BRepCheck_Analyzer(b.shape).IsValid() == Standard_True);
            totalVol += shapeVolume(b.shape);
        }
        assert(std::abs(totalVol - 3000.0) < 1e-3);
    }

    // 4c. Circular count=4, 360 deg (separate bodies)
    {
        Model::PartDocument doc;
        auto* lug = addBoxExtrude(doc, 20.0, -5.0, 10.0, 10.0, 10.0);
        auto circ = std::make_unique<Model::Pattern3DFeature>(doc.nextObjectId());
        circ->setTargetBody(lug); circ->setMode(Model::Pattern3DMode::Circular);
        circ->setAxisOrigin(Geometry::Point3::origin()); circ->setAxisDirection(Geometry::Vector3::unitZ());
        circ->setCount(4); circ->setTotalAngleDeg(360.0); circ->setFuseWithParent(false);
        doc.addFeature(std::move(circ)); doc.recompute();
        assert(doc.bodyRegistry().activeCount() == 4 && doc.bodyRegistry().consumedCount() == 0);
    }

    // 4d. Circular count=4, 360 deg (fuseWithParent = true -> overlapping hub cross = 9000 mm^3)
    {
        Model::PartDocument doc;
        auto* arm = addBoxExtrude(doc, -5.0, -5.0, 30.0, 10.0, 10.0);
        auto circ = std::make_unique<Model::Pattern3DFeature>(doc.nextObjectId());
        circ->setTargetBody(arm); circ->setMode(Model::Pattern3DMode::Circular);
        circ->setAxisOrigin(Geometry::Point3::origin()); circ->setAxisDirection(Geometry::Vector3::unitZ());
        circ->setCount(4); circ->setTotalAngleDeg(360.0); circ->setFuseWithParent(true);
        auto* circPtr = circ.get();
        doc.addFeature(std::move(circ)); doc.recompute();

        assert(circPtr->isValid() && doc.bodyRegistry().activeCount() == 1 && doc.bodyRegistry().consumedCount() == 1);
        assert(BRepCheck_Analyzer(circPtr->shape()).IsValid() == Standard_True);
        assert(std::abs(shapeVolume(circPtr->shape()) - 9000.0) / 9000.0 < 1e-4);

        // Negative: count > 256 cap rejected cleanly (both Linear and Circular)
        Model::Pattern3DFeature badLin(doc.nextObjectId());
        badLin.setTargetBody(arm); badLin.setMode(Model::Pattern3DMode::Linear);
        badLin.setLinearDirection(Geometry::Vector3::unitX()); badLin.setLinearSpacingMm(5.0);
        badLin.setCount(300);
        assert(!badLin.recompute() && !badLin.isValid() && badLin.resultBodies().empty());

        Model::Pattern3DFeature badCirc(doc.nextObjectId());
        badCirc.setTargetBody(arm); badCirc.setMode(Model::Pattern3DMode::Circular);
        badCirc.setAxisDirection(Geometry::Vector3::unitZ()); badCirc.setTotalAngleDeg(360.0);
        badCirc.setCount(300);
        assert(!badCirc.recompute() && !badCirc.isValid() && badCirc.resultBodies().empty());
    }
}

void testStepImportAndTransformBody()
{
    std::cout << "[Test 5] StepHardwareImporter + ImportedBodyFeature + TransformBodyFeature..." << std::endl;
    QTemporaryDir tempDir;
    assert(tempDir.isValid());
    const QString stepPath = tempDir.filePath(QStringLiteral("hardware_block.step"));

    // Export a 30x20x10 box (vol = 6000 mm^3, centroid = (15, 10, 5)) to STEP
    {
        Model::PartDocument srcDoc;
        addBoxExtrude(srcDoc, 0.0, 0.0, 30.0, 20.0, 10.0);
        srcDoc.recompute();
        const auto expRes = Model::StepPartExporter::exportDocument(srcDoc, stepPath);
        assert(expRes.ok);
        assert(expRes.exportedBodyCount == 1);
    }

    // Re-import via StepHardwareImporter + ImportedBodyFeature
    TopoDS_Shape directShape;
    QString err;
    assert(Model::StepHardwareImporter::importStepFile(stepPath, directShape, err));
    assert(err.isEmpty());
    assert(std::abs(shapeVolume(directShape) - 6000.0) / 6000.0 < 1e-5);

    Model::PartDocument doc;
    auto imp = std::make_unique<Model::ImportedBodyFeature>(doc.nextObjectId());
    imp->setSourceStepPath(stepPath);
    auto* impPtr = imp.get();
    doc.addFeature(std::move(imp));

    // 5a. Move (15, -20, 35) + Rotate (0, 0, 45 deg) around centroid
    auto moveRot = std::make_unique<Model::TransformBodyFeature>(doc.nextObjectId());
    moveRot->setTargetBody(impPtr);
    moveRot->setTranslationMm(Geometry::Vector3(15.0, -20.0, 35.0));
    moveRot->setRotationEulerDeg(Geometry::Vector3(0.0, 0.0, 45.0));
    auto* moveRotPtr = moveRot.get();
    doc.addFeature(std::move(moveRot));
    doc.recompute();

    assert(impPtr->isValid());
    assert(moveRotPtr->isValid());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(doc.bodyRegistry().consumedCount() == 1);
    assert(BRepCheck_Analyzer(moveRotPtr->shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(moveRotPtr->shape()) - 6000.0) / 6000.0 < 1e-6);

    const gp_Pnt cg = shapeCentroid(moveRotPtr->shape());
    std::cout << "  [Move+Rot45] centroid=(" << cg.X() << ", " << cg.Y() << ", " << cg.Z() << ")" << std::endl;
    assert(std::abs(cg.X() - 30.0) < 1e-4);
    assert(std::abs(cg.Y() - (-10.0)) < 1e-4);
    assert(std::abs(cg.Z() - 40.0) < 1e-4);

    Bnd_Box rotBox;
    BRepBndLib::AddOptimal(moveRotPtr->shape(), rotBox, Standard_True, Standard_False);
    double xmin = 0, ymin = 0, zmin = 0, xmax = 0, ymax = 0, zmax = 0;
    rotBox.Get(xmin, ymin, zmin, xmax, ymax, zmax);
    const double expectedSpan = (30.0 + 20.0) / std::sqrt(2.0);
    assert(std::abs((xmax - xmin) - expectedSpan) < 0.05);
    assert(std::abs((ymax - ymin) - expectedSpan) < 0.05);

    // 5b. Plane-to-plane Align: XY at (0,0,0) -> plane at (100,50,20) with normal (0,-1,0), xAxis (1,0,0)
    Model::TransformBodyFeature alignFeat(doc.nextObjectId());
    alignFeat.setTargetBody(impPtr);
    alignFeat.setAlignEnabled(true);
    alignFeat.setAlignPlanes(
        Geometry::Plane::XY(),
        Geometry::Plane(Geometry::Point3(100.0, 50.0, 20.0),
                        Geometry::Vector3(0.0, -1.0, 0.0),
                        Geometry::Vector3(1.0, 0.0, 0.0)));
    assert(alignFeat.recompute());
    assert(BRepCheck_Analyzer(alignFeat.shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(alignFeat.shape()) - 6000.0) / 6000.0 < 1e-6);
    const gp_Pnt acg = shapeCentroid(alignFeat.shape());
    std::cout << "  [Align] centroid=(" << acg.X() << ", " << acg.Y() << ", " << acg.Z() << ")" << std::endl;
    assert(std::abs(acg.X() - 115.0) < 1e-4);
    assert(std::abs(acg.Y() - 45.0) < 1e-4);
    assert(std::abs(acg.Z() - 30.0) < 1e-4);
}

void testTcprojV2ModifyRoundTrip()
{
    std::cout << "[Test 6] .tcproj v2 round-trip (OffsetFace, Shell, SplitBody, Pattern3D, TransformBody)..." << std::endl;
    QTemporaryDir tempDir;
    assert(tempDir.isValid());
    const QString stepPath = tempDir.filePath(QStringLiteral("bracket_lug.step"));
    const QString projPath = tempDir.filePath(QStringLiteral("batch09_modify.tcproj"));

    {
        Model::PartDocument stepDoc;
        addBoxExtrude(stepDoc, 0.0, 0.0, 20.0, 20.0, 10.0);
        stepDoc.recompute();
        assert(Model::StepPartExporter::exportDocument(stepDoc, stepPath).ok);
    }

    Model::PartDocument doc;
    doc.setName(QStringLiteral("Batch09ModifyRoundTrip"));

    // Chain 1: Extrude -> OffsetFace(+5) -> Shell(wall=2.5) -> 1 active body
    auto* b1 = addBoxExtrude(doc, 0.0, 0.0, 40.0, 40.0, 20.0);
    doc.recompute();
    const int topIdx = Model::OffsetFaceFeature::findFaceIndexByNormal(b1->shape(), 0.0, 0.0, 1.0);
    auto off = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
    off->setTargetBody(b1);
    off->setFaceIndex(topIdx);
    off->setOffsetMm(5.0);
    auto* offPtr = off.get();
    doc.addFeature(std::move(off));
    doc.recompute();

    const int topIdxAfter = Model::OffsetFaceFeature::findFaceIndexByNormal(offPtr->shape(), 0.0, 0.0, 1.0);
    auto sh = std::make_unique<Model::ShellFeature>(doc.nextObjectId());
    sh->setTargetBody(offPtr); sh->setWallThicknessMm(2.5); sh->setOpenFaceIndices({topIdxAfter});
    const int shId = sh->id(); doc.addFeature(std::move(sh));

    // Chain 2: Extrude -> SplitBody(clampGap=2.0) -> 2 active bodies
    auto* b2 = addBoxExtrude(doc, 80.0, -20.0, 60.0, 40.0, 20.0);
    auto sp = std::make_unique<Model::SplitBodyFeature>(doc.nextObjectId());
    sp->setTargetBody(b2);
    sp->setSplitPlane(Geometry::Plane(Geometry::Point3(110.0, 0.0, 0.0), Geometry::Vector3::unitX()));
    sp->setClampGapMm(2.0);
    const int spId = sp->id(); doc.addFeature(std::move(sp));

    // Chain 3: Extrude -> Pattern3D(Linear, count=3, spacing=30) -> 3 active bodies
    auto* b3 = addBoxExtrude(doc, -100.0, 0.0, 10.0, 10.0, 10.0);
    auto pat = std::make_unique<Model::Pattern3DFeature>(doc.nextObjectId());
    pat->setTargetBody(b3); pat->setMode(Model::Pattern3DMode::Linear);
    pat->setLinearDirection(Geometry::Vector3::unitY()); pat->setLinearSpacingMm(30.0);
    pat->setCount(3); pat->setFuseWithParent(false);
    const int patId = pat->id(); doc.addFeature(std::move(pat));

    // Chain 4: ImportedBody -> TransformBody -> 1 active body
    auto imp = std::make_unique<Model::ImportedBodyFeature>(doc.nextObjectId());
    imp->setSourceStepPath(stepPath);
    auto* impPtr = imp.get(); doc.addFeature(std::move(imp));

    auto xf = std::make_unique<Model::TransformBodyFeature>(doc.nextObjectId());
    xf->setTargetBody(impPtr); xf->setTranslationMm(Geometry::Vector3(10.0, 20.0, 30.0));
    xf->setRotationEulerDeg(Geometry::Vector3(0.0, 0.0, 30.0));
    const int xfId = xf->id(); doc.addFeature(std::move(xf));

    doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 7);
    const double shVolBefore = shapeVolume(doc.feature(shId)->shape());
    const double spVolBefore = shapeVolume(doc.feature(spId)->shape());
    const double xfVolBefore = shapeVolume(doc.feature(xfId)->shape());

    Model::ProjectMetadataV2 saveMeta, loadMeta;
    QString err;
    assert(Model::ProjectSerializerV2::saveToFile(doc, saveMeta, projPath, &err));
    assert(err.isEmpty());

    Model::PartDocument reloaded;
    assert(Model::ProjectSerializerV2::loadFromFile(reloaded, loadMeta, projPath, &err));
    assert(err.isEmpty());
    assert(reloaded.bodyRegistry().activeCount() == 7);
    assert(reloaded.bodyRegistry().consumedCount() == doc.bodyRegistry().consumedCount());

    auto* rSh = dynamic_cast<Model::ShellFeature*>(reloaded.feature(shId));
    auto* rSp = dynamic_cast<Model::SplitBodyFeature*>(reloaded.feature(spId));
    auto* rPat = dynamic_cast<Model::Pattern3DFeature*>(reloaded.feature(patId));
    auto* rXf = dynamic_cast<Model::TransformBodyFeature*>(reloaded.feature(xfId));
    assert(rSh && rSp && rPat && rXf);
    assert(rSh->isValid() && std::abs(shapeVolume(rSh->shape()) - shVolBefore) < 1e-2);
    assert(rSp->isValid() && rSp->resultBodies().size() == 2 && std::abs(shapeVolume(rSp->shape()) - spVolBefore) < 1e-2);
    assert(rPat->isValid() && rPat->resultBodies().size() == 2);
    assert(rXf->isValid() && std::abs(shapeVolume(rXf->shape()) - xfVolBefore) < 1e-2);

    // Verify missing STEP source degrades gracefully without failing .tcproj load
    Model::PartDocument missingDoc;
    auto missImp = std::make_unique<Model::ImportedBodyFeature>(missingDoc.nextObjectId());
    missImp->setSourceStepPath(tempDir.filePath(QStringLiteral("does_not_exist.step")));
    const int missId = missImp->id();
    missingDoc.addFeature(std::move(missImp));
    const QString missProj = tempDir.filePath(QStringLiteral("missing_step.tcproj"));
    assert(Model::ProjectSerializerV2::saveToFile(missingDoc, saveMeta, missProj, &err));
    Model::PartDocument reloadedMissing;
    assert(Model::ProjectSerializerV2::loadFromFile(reloadedMissing, loadMeta, missProj, &err));
    auto* rMiss = dynamic_cast<Model::ImportedBodyFeature*>(reloadedMissing.feature(missId));
    assert(rMiss != nullptr && !rMiss->hasShape() && !rMiss->warningMessage().isEmpty());
}

void testRemoveParentFeatureClearsZombieBodies()
{
    std::cout << "[Test 7] PartDocument::removeFeature clears downstream SplitBody + Pattern3D zombie bodies..." << std::endl;
    Model::PartDocument doc;
    auto* base = addBoxExtrude(doc, -30.0, -20.0, 60.0, 40.0, 20.0);
    const int baseId = base->id();

    auto split = std::make_unique<Model::SplitBodyFeature>(doc.nextObjectId());
    split->setTargetBody(base);
    split->setSplitPlane(Geometry::Plane::YZ());
    split->setClampGapMm(2.0);
    auto* splitPtr = split.get();
    doc.addFeature(std::move(split));

    auto pat = std::make_unique<Model::Pattern3DFeature>(doc.nextObjectId());
    pat->setTargetBody(splitPtr);
    pat->setMode(Model::Pattern3DMode::Linear);
    pat->setLinearDirection(Geometry::Vector3::unitY());
    pat->setLinearSpacingMm(80.0);
    pat->setCount(2);
    auto* patPtr = pat.get();
    doc.addFeature(std::move(pat));

    doc.recompute();
    assert(splitPtr->isValid() && patPtr->isValid() && doc.bodyRegistry().activeCount() >= 2);

    assert(doc.removeFeature(baseId));
    assert(doc.bodyRegistry().activeCount() == 0);
    assert(doc.shape().IsNull());
    assert(!splitPtr->hasShape() && splitPtr->resultBodies().empty());
    assert(!patPtr->hasShape() && patPtr->resultBodies().empty());
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testOffsetFaceFeature();
    testShellFeature();
    testSplitBodyFeature();
    testPattern3DFeature();
    testStepImportAndTransformBody();
    testTcprojV2ModifyRoundTrip();
    testRemoveParentFeatureClearsZombieBodies();
    std::cout << "ALL SolidModifyAndSplitTest assertions PASSED." << std::endl;
    return 0;
}
