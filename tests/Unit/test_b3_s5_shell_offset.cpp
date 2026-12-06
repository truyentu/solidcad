// tests/Unit/test_b3_s5_shell_offset.cpp
// Stage B-3 Slice B3-S5: Shell UX cleanup (0-face Closed Hollow + pink removed faces + chips)
// and OffsetFace cylindrical radial offset (through-hole, blind-hole, external boss, multi-face, .tcproj).
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceCylinderOps.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <solid/SolidModifyTools.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
#include <QUndoStack>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <cassert>
#include <cmath>
#include <iostream>

using namespace TubeCAD;

namespace {

constexpr double kPi = 3.14159265358979323846;

double shapeVolume(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(s, props);
    return props.Mass();
}

int countFaces(const TopoDS_Shape& s)
{
    int n = 0;
    for (TopExp_Explorer exp(s, TopAbs_FACE); exp.More(); exp.Next()) ++n;
    return n;
}

int findCylFaceIndex(const TopoDS_Shape& s)
{
    int idx = 0;
    for (TopExp_Explorer exp(s, TopAbs_FACE); exp.More(); exp.Next(), ++idx) {
        BRepAdaptor_Surface surf(TopoDS::Face(exp.Current()));
        if (surf.GetType() == GeomAbs_Cylinder) return idx;
    }
    return -1;
}

Model::ExtrudeFeature* addBoxExtrude(Model::PartDocument& doc, double x0, double y0, double w, double h, double d)
{
    Model::Sketch* skPtr = doc.addSketch(Geometry::Plane::XY());
    auto* p0 = skPtr->addPoint(x0, y0);
    auto* p1 = skPtr->addPoint(x0 + w, y0);
    auto* p2 = skPtr->addPoint(x0 + w, y0 + h);
    auto* p3 = skPtr->addPoint(x0, y0 + h);
    skPtr->addLine(p0, p1); skPtr->addLine(p1, p2); skPtr->addLine(p2, p3); skPtr->addLine(p3, p0);

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(skPtr);
    ext->setDepth(d);
    Model::ExtrudeFeature* ptr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();
    return ptr;
}

Model::ImportedBodyFeature* addImportedSolid(Model::PartDocument& doc, const TopoDS_Shape& shape, const QString& name)
{
    auto imp = std::make_unique<Model::ImportedBodyFeature>(doc.nextObjectId());
    imp->setName(name);
    imp->setImportedShape(shape);
    Model::ImportedBodyFeature* ptr = imp.get();
    doc.addFeature(std::move(imp));
    doc.recompute();
    return ptr;
}

void testShellSchemaCleanupAndClosedHollow()
{
    std::cout << "[B3-S5.1] ShellTool schema cleanup + 0-face Closed Hollow + pink highlight + chip remove..." << std::endl;
    Model::PartDocument doc;
    addBoxExtrude(doc, 0.0, 0.0, 40.0, 40.0, 30.0); // 48000 mm^3

    App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool([&doc]() { return std::make_unique<App::ShellTool>(&doc); });
    App::InteractionCoordinator coord(reg, &stack);
    assert(coord.activateTool(QStringLiteral("part.shell")));

    const auto schema = coord.activeTool()->propertySchema();
    // Decision D4: openFaceIndex and hollowCavity MUST NOT appear in UI schema!
    assert(schema.findFieldByKey(QStringLiteral("openFaceIndex")) == nullptr);
    assert(schema.findFieldByKey(QStringLiteral("hollowCavity")) == nullptr);
    assert(schema.findFieldByKey(QStringLiteral("wallThicknessMm")) != nullptr);
    assert(schema.findFieldByKey(QStringLiteral("outward")) != nullptr);

    auto* sh = dynamic_cast<App::ShellTool*>(coord.activeTool());
    assert(sh != nullptr);
    assert(sh->isHollowCavityMode());
    assert(sh->chipLabels().isEmpty());
    assert(sh->buildRemovedFacesCompound().IsNull());

    // 0 faces picked -> Closed Hollow Cavity (40*40*30 - 34*34*24 = 48000 - 27744 = 20256 mm^3)
    coord.handlePropertyChanged(QStringLiteral("wallThicknessMm"), 3.0);
    assert(coord.requestCommit());
    const double volClosed = shapeVolume(doc.shape());
    std::cout << "  Closed Hollow vol=" << volClosed << " mm^3 (expected 20256)" << std::endl;
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    assert(std::abs(volClosed - 20256.0) < 1.0);

    // Undo back to solid box, then pick top face -> open shell (16788 mm^3) + pink highlight compound
    assert(coord.undo());
    assert(coord.activateTool(QStringLiteral("part.shell")));
    sh = dynamic_cast<App::ShellTool*>(coord.activeTool());
    assert(sh->toggleFaceByNormal(-1, {0.0, 0.0, 1.0}));
    assert(!sh->isHollowCavityMode());
    assert(sh->chipLabels().size() == 1);
    const TopoDS_Shape pinkComp = sh->buildRemovedFacesCompound();
    assert(!pinkComp.IsNull() && countFaces(pinkComp) == 1);

    // Remove chip -> returns to Closed Hollow
    assert(sh->removeChipAt(0, 0));
    assert(sh->isHollowCavityMode());
    assert(sh->chipLabels().isEmpty());
    assert(sh->buildRemovedFacesCompound().IsNull());

    // Re-pick top face and commit open-top shell
    assert(sh->toggleFaceByNormal(-1, {0.0, 0.0, 1.0}));
    assert(coord.requestCommit());
    const double volOpen = shapeVolume(doc.shape());
    std::cout << "  Open-top Shell vol=" << volOpen << " mm^3 (expected 16788)" << std::endl;
    assert(std::abs(volOpen - 16788.0) < 1.0);
}

void testOffsetFaceThroughAndBlindHole()
{
    std::cout << "[B3-S5.2] OffsetFace Cylindrical Through-Hole enlarge/shrink + Blind-Hole bottom preservation..." << std::endl;
    const TopoDS_Shape block = BRepPrimAPI_MakeBox(gp_Pnt(-20, -20, 0), 40.0, 40.0, 20.0).Shape();
    const TopoDS_Shape thruCyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -2), gp_Dir(0, 0, 1)), 5.0, 24.0).Shape();
    const TopoDS_Shape blockWithThru = BRepAlgoAPI_Cut(block, thruCyl).Shape();
    const double volThru0 = shapeVolume(blockWithThru); // 32000 - pi*25*20

    // Enlarge through hole: R=5 -> R=7 (offsetMm = -2.0 -> removes material along inward normal)
    {
        Model::PartDocument doc;
        auto* imp = addImportedSolid(doc, blockWithThru, QStringLiteral("ThruBlock"));
        const int cylIdx = findCylFaceIndex(imp->shape());
        assert(cylIdx >= 0);

        App::CommandRegistry reg;
        QUndoStack stack;
        reg.registerTool([&doc]() { return std::make_unique<App::OffsetFaceTool>(&doc); });
        App::InteractionCoordinator coord(reg, &stack);
        assert(coord.activateTool(QStringLiteral("part.offset_face")));

        // Verify faceIndex removed from UI schema!
        assert(coord.activeTool()->propertySchema().findFieldByKey(QStringLiteral("faceIndex")) == nullptr);

        auto* tool = dynamic_cast<App::OffsetFaceTool*>(coord.activeTool());
        assert(tool->pickFaceAtPoint(imp->id(), {5.0, 0.0, 10.0}, {-1.0, 0.0, 0.0}));
        coord.handlePropertyChanged(QStringLiteral("offsetMm"), -2.0);
        assert(tool->liveMetricText().contains(QStringLiteral("10.0")));
        assert(tool->liveMetricText().contains(QStringLiteral("14.0")));

        // Verify real radial normal on cylinder (at anchor point, normal points inward toward axis!)
        Eigen::Vector3d anchor, nrm;
        assert(tool->primaryFaceAnchorAndNormal(anchor, nrm));
        assert(std::abs(nrm.z()) < 0.05);

        assert(coord.requestCommit());
        const double volEnlarged = shapeVolume(doc.shape());
        const double expectedDrop = kPi * (7.0 * 7.0 - 5.0 * 5.0) * 20.0;
        std::cout << "  Through-hole enlarge drop=" << (volThru0 - volEnlarged) << " expected=" << expectedDrop << std::endl;
        assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
        assert(std::abs((volThru0 - volEnlarged) - expectedDrop) < 2.0);
    }

    // Shrink through hole: R=5 -> R=3.5 (offsetMm = +1.5 -> adds material)
    {
        Model::PartDocument doc;
        auto* imp = addImportedSolid(doc, blockWithThru, QStringLiteral("ThruBlockShrink"));
        const int cylIdx = findCylFaceIndex(imp->shape());
        auto feat = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
        feat->setTargetBody(imp);
        feat->setFaceIndex(cylIdx);
        feat->setOffsetMm(1.5);
        assert(feat->recompute());
        const double expectedGain = kPi * (5.0 * 5.0 - 3.5 * 3.5) * 20.0;
        const double gain = shapeVolume(feat->shape()) - volThru0;
        std::cout << "  Through-hole shrink gain=" << gain << " expected=" << expectedGain << std::endl;
        assert(std::abs(gain - expectedGain) < 2.0);

        // Guard R_new < 0.1 mm must fail cleanly
        feat->setOffsetMm(4.95);
        assert(!feat->recompute());
    }

    // Blind hole (z=10..20, R=5): enlarge by -2.0 -> R=7 ONLY for depth 10 mm (bottom at z=10 preserved!)
    {
        const TopoDS_Shape blindCyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 10), gp_Dir(0, 0, 1)), 5.0, 12.0).Shape();
        const TopoDS_Shape blockWithBlind = BRepAlgoAPI_Cut(block, blindCyl).Shape();
        const double volBlind0 = shapeVolume(blockWithBlind);

        Model::PartDocument doc;
        auto* imp = addImportedSolid(doc, blockWithBlind, QStringLiteral("BlindBlock"));
        const int cylIdx = findCylFaceIndex(imp->shape());
        assert(cylIdx >= 0);

        auto feat = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
        feat->setTargetBody(imp);
        feat->setFaceIndex(cylIdx);
        feat->setOffsetMm(-2.0);
        assert(feat->recompute());
        const double expectedDrop = kPi * (7.0 * 7.0 - 5.0 * 5.0) * 10.0;
        const double actualDrop = volBlind0 - shapeVolume(feat->shape());
        std::cout << "  Blind-hole enlarge drop=" << actualDrop << " expected=" << expectedDrop << std::endl;
        assert(BRepCheck_Analyzer(feat->shape()).IsValid() == Standard_True);
        assert(std::abs(actualDrop - expectedDrop) < 2.0);
    }
}

void testOffsetFaceExternalBossAndMultiFaceRoundTrip()
{
    std::cout << "[B3-S5.3] External boss grow/shrink + Multi-face Offset + real flip arrow + .tcproj round-trip..." << std::endl;
    // External boss R=8, h=15 on 40x40x10 plate (STEP-like ImportedBody)
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(gp_Pnt(-20, -20, 0), 40.0, 40.0, 10.0).Shape();
    const TopoDS_Shape boss = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 10), gp_Dir(0, 0, 1)), 8.0, 15.0).Shape();
    const TopoDS_Shape fused = BRepAlgoAPI_Fuse(plate, boss).Shape();
    const double vol0 = shapeVolume(fused);

    {
        Model::PartDocument doc;
        auto* imp = addImportedSolid(doc, fused, QStringLiteral("StepBoss"));
        const int cylIdx = findCylFaceIndex(imp->shape());
        assert(cylIdx >= 0);

        auto featGrow = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
        featGrow->setTargetBody(imp);
        featGrow->setFaceIndex(cylIdx);
        featGrow->setOffsetMm(2.0); // R=8 -> R=10
        assert(featGrow->recompute());
        const double expGrow = kPi * (10.0 * 10.0 - 8.0 * 8.0) * 15.0;
        assert(std::abs((shapeVolume(featGrow->shape()) - vol0) - expGrow) < 2.0);

        auto featShrink = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
        featShrink->setTargetBody(imp);
        featShrink->setFaceIndex(cylIdx);
        featShrink->setOffsetMm(-2.0); // R=8 -> R=6
        assert(featShrink->recompute());
        const double expShrink = kPi * (8.0 * 8.0 - 6.0 * 6.0) * 15.0;
        assert(std::abs((vol0 - shapeVolume(featShrink->shape())) - expShrink) < 2.0);
    }

    // Multi-face OffsetFace (+X and +Z by +5 mm on 40x30x10 box -> 45x30x15 = 20250 mm^3) + .tcproj round-trip
    Model::PartDocument doc;
    auto* box = addBoxExtrude(doc, 0.0, 0.0, 40.0, 30.0, 10.0);

    App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool([&doc]() { return std::make_unique<App::OffsetFaceTool>(&doc); });
    App::InteractionCoordinator coord(reg, &stack);
    assert(coord.activateTool(QStringLiteral("part.offset_face")));
    auto* tool = dynamic_cast<App::OffsetFaceTool*>(coord.activeTool());

    // Pick +X side face first (replaces default), verify real +X normal!
    assert(tool->pickFaceAtPoint(box->id(), {40.0, 15.0, 5.0}, {1.0, 0.0, 0.0}));
    Eigen::Vector3d anchor, normal;
    assert(tool->primaryFaceAnchorAndNormal(anchor, normal));
    assert(normal.x() > 0.99 && std::abs(normal.z()) < 0.01);

    // Pick +Z top face second (adds multi-face!)
    assert(tool->pickFaceAtPoint(box->id(), {20.0, 15.0, 10.0}, {0.0, 0.0, 1.0}));
    assert(tool->chipLabels().size() == 2);
    coord.handlePropertyChanged(QStringLiteral("offsetMm"), 5.0);
    assert(coord.requestCommit());

    const double volMulti = shapeVolume(doc.shape());
    std::cout << "  Multi-face (+X & +Z by +5mm) vol=" << volMulti << " mm^3 (expected 20250)" << std::endl;
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    assert(std::abs(volMulti - 20250.0) < 1.0);

    // .tcproj v2 round-trip preserving extraFaceRefs
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString path = tmpDir.filePath(QStringLiteral("b3_s5_offset.tcproj"));
    Model::ProjectMetadataV2 meta;
    QString err;
    assert(Model::ProjectSerializerV2::saveToFile(doc, meta, path, &err));

    Model::PartDocument loaded;
    Model::ProjectMetadataV2 loadedMeta;
    assert(Model::ProjectSerializerV2::loadFromFile(loaded, loadedMeta, path, &err));
    assert(BRepCheck_Analyzer(loaded.shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(loaded.shape()) - 20250.0) < 1.0);
    bool foundExtra = false;
    for (const auto* f : loaded.features()) {
        if (const auto* off = dynamic_cast<const Model::OffsetFaceFeature*>(f)) {
            if (off->extraFaceRefs().size() == 1) foundExtra = true;
        }
    }
    assert(foundExtra);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testShellSchemaCleanupAndClosedHollow();
    testOffsetFaceThroughAndBlindHole();
    testOffsetFaceExternalBossAndMultiFaceRoundTrip();
    std::cout << "PASS: StageB3ShellOffsetTest" << std::endl;
    return 0;
}
