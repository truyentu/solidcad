// tests/Unit/test_b2_s5_sweep_loft_rib.cpp
// Stage B-2 Slice B2-S5 (B2-05a/b/c): Circular/3D-Edge Sweep, Loft 3+/Connectors/Normal/Guides, Arc Rib & Cancel Stability
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <solid/RibTool.h>
#include <solid/SweepLoftTools.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include <QCoreApplication>
#include <QUndoStack>

#include <cmath>
#include <iostream>
#include <memory>

using namespace TubeCAD;
using namespace TubeCAD::Model;
using namespace TubeCAD::Geometry;

namespace {

constexpr double kPi = 3.14159265358979323846;
int g_failCount = 0;

void expect(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failCount;
    } else {
        std::cout << "[PASS] " << msg << "\n";
    }
}

double shapeVol(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return std::abs(p.Mass());
}

void addRect(Sketch& sk, double x0, double y0, double x1, double y1, bool reverseOrder = false)
{
    auto* p0 = sk.addPoint(x0, y0);
    auto* p1 = sk.addPoint(x1, y0);
    auto* p2 = sk.addPoint(x1, y1);
    auto* p3 = sk.addPoint(x0, y1);
    if (!reverseOrder) {
        sk.addLine(p0, p1); sk.addLine(p1, p2); sk.addLine(p2, p3); sk.addLine(p3, p0);
    } else {
        sk.addLine(p0, p3); sk.addLine(p3, p2); sk.addLine(p2, p1); sk.addLine(p1, p0);
    }
    sk.recompute();
}

void testCircularPipe3DEdgeAndTightBendSweep()
{
    PartDocument doc;
    // 1. 1-Click Circular Solid Rod (D=12 mm, L=100 mm) - ZERO profile sketch needed!
    auto* pathSk = doc.addSketch(Plane::XY());
    auto* a = pathSk->addPoint(0.0, 0.0);
    auto* b = pathSk->addPoint(100.0, 0.0);
    pathSk->addLine(a, b);
    pathSk->recompute();

    auto swSolid = std::make_unique<SweepFeature>(doc.nextObjectId());
    swSolid->setProfileMode(SweepProfileMode::CircularProfile);
    swSolid->setCircularDiameterMm(12.0);
    swSolid->setPathSketch(pathSk);
    expect(swSolid->recompute() && swSolid->isValid() && BRepCheck_Analyzer(swSolid->shape()).IsValid() == Standard_True,
           "S5.1: 1-Click Circular Profile Sweep builds valid solid without profile sketch");
    const double expRod = kPi * 36.0 * 100.0;
    expect(std::abs(shapeVol(swSolid->shape()) - expRod) < 25.0,
           "S5.1: Circular solid rod volume matches pi*6^2*100 (~11310 mm^3)");

    // 2. Hollow Circular Pipe Sweep (OD=20 mm, wall=2 mm -> R_out=10, R_in=8, L=100 mm)
    auto swPipe = std::make_unique<SweepFeature>(doc.nextObjectId());
    swPipe->setProfileMode(SweepProfileMode::CircularProfile);
    swPipe->setCircularDiameterMm(20.0);
    swPipe->setThinWallThicknessMm(2.0);
    swPipe->setPathSketch(pathSk);
    auto* pipePtr = swPipe.get();
    doc.addFeature(std::move(swPipe));
    doc.recompute();
    const double expPipe = kPi * (100.0 - 64.0) * 100.0;
    expect(pipePtr->isValid() && BRepCheck_Analyzer(pipePtr->shape()).IsValid() == Standard_True &&
               std::abs(shapeVol(pipePtr->shape()) - expPipe) < 35.0,
           "S5.1: Hollow Circular Pipe Sweep builds valid tube (vol ~11310 mm^3)");

    // 3. 3D B-Rep Edge Path Sweep on an existing box
    auto* boxSk = doc.addSketch(Plane::XY());
    addRect(*boxSk, 0.0, 0.0, 60.0, 40.0);
    auto box = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    box->setSketch(boxSk);
    box->setDepth(20.0);
    auto* boxPtr = box.get();
    doc.addFeature(std::move(box));
    doc.recompute();

    TopoRef pickedEdgeRef;
    for (TopExp_Explorer ee(boxPtr->shape(), TopAbs_EDGE); ee.More(); ee.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(ee.Current()));
        if (c.GetType() == GeomAbs_Line) {
            pickedEdgeRef = SolidEdgeSelector::captureEdgeRef(1, boxPtr->id(), TopoDS::Edge(ee.Current()), boxPtr->shape(), boxPtr->shapeHistory());
            if (pickedEdgeRef.isValidRef()) break;
        }
    }
    expect(pickedEdgeRef.isValidRef(), "S5.1: Captured 3D linear B-Rep edge TopoRef from Extrude box");

    auto swEdge = std::make_unique<SweepFeature>(doc.nextObjectId());
    swEdge->setProfileMode(SweepProfileMode::CircularProfile);
    swEdge->setCircularDiameterMm(8.0);
    swEdge->setPathEdgeRefs({pickedEdgeRef}, boxPtr);
    expect(swEdge->recompute() && swEdge->isValid() && BRepCheck_Analyzer(swEdge->shape()).IsValid() == Standard_True,
           "S5.1: Circular Sweep directly along 3D B-Rep Edge succeeds");

    // 4. Tight-bend self-intersection guard (R_bend=8 mm <= R_out=10 mm)
    auto* tightArcSk = doc.addSketch(Plane::XY());
    auto* c = tightArcSk->addPoint(0.0, 0.0);
    auto* s0 = tightArcSk->addPoint(8.0, 0.0);
    auto* s1 = tightArcSk->addPoint(0.0, 8.0);
    tightArcSk->addArc(c, s0, s1);
    tightArcSk->recompute();
    auto swTight = std::make_unique<SweepFeature>(doc.nextObjectId());
    swTight->setProfileMode(SweepProfileMode::CircularProfile);
    swTight->setCircularDiameterMm(20.0);
    swTight->setPathSketch(tightArcSk);
    expect(!swTight->recompute() && swTight->errorMessage().contains(QStringLiteral("ERR_SWEEP_SELF_INTERSECT")),
           "S5.1: Tight bend R=8 <= R_out=10 triggers ERR_SWEEP_SELF_INTERSECT cleanly");

    // 5. SweepTool Circular Profile validates with only 1 sketch in document!
    PartDocument singleDoc;
    auto* singlePath = singleDoc.addSketch(Plane::XY());
    auto* u0 = singlePath->addPoint(0.0, 0.0);
    auto* u1 = singlePath->addPoint(50.0, 0.0);
    singlePath->addLine(u0, u1);
    singlePath->recompute();
    App::SweepTool swTool(&singleDoc);
    App::ToolContext ctx;
    swTool.onActivate(ctx);
    swTool.onPropertyChanged(QStringLiteral("profileMode"), 1);
    swTool.onPropertyChanged(QStringLiteral("circularDiameterMm"), 16.0);
    expect(swTool.isReadyToPreview(), "S5.1: SweepTool in Circular Profile mode works with 1 path sketch");
}

void testLoft3PlusUntwistNormalAndGuide()
{
    PartDocument doc;
    // 3 sections at z=0 (40x40), z=30 (60x60), z=60 (40x40)
    auto* s0 = doc.addSketch(Plane(Point3(0, 0, 0), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    addRect(*s0, -20, -20, 20, 20);
    auto* s1 = doc.addSketch(Plane(Point3(0, 0, 30), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    addRect(*s1, -30, -30, 30, 30);
    auto* s2 = doc.addSketch(Plane(Point3(0, 0, 60), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    addRect(*s2, -20, -20, 20, 20);

    auto lf3 = std::make_unique<LoftFeature>(doc.nextObjectId());
    lf3->setSectionSketches({s0, s1, s2});
    lf3->setStartConstraint(LoftEndConstraint::NormalToProfile);
    lf3->setEndConstraint(LoftEndConstraint::NormalToProfile);
    auto* lf3Ptr = lf3.get();
    doc.addFeature(std::move(lf3));
    doc.recompute();

    expect(lf3Ptr->isValid() && BRepCheck_Analyzer(lf3Ptr->shape()).IsValid() == Standard_True &&
               lf3Ptr->computedConnectorPoints3D().size() == 3ULL,
           "S5.2: 3-section Loft with Normal-to-Profile builds valid solid & 3 connector points");

    // Verify FeatureRegistry preserves ALL 3 section IDs (never drops middle section!)
    const auto* def = FeatureRegistry::instance().findByFeature(*lf3Ptr);
    expect(def != nullptr, "S5.2: LoftFeatureDef found in FeatureRegistry");
    if (def) {
        const ParamBag bag = def->extractParams(*lf3Ptr);
        const auto ids = bag.objectListOr(QStringLiteral("sectionSketchIds"));
        expect(ids.size() == 3ULL && ids[0] == s0->id() && ids[1] == s1->id() && ids[2] == s2->id(),
               "S5.2: FeatureRegistry extractParams preserves all 3 Loft section IDs");
    }

    // Auto-untwist: opposing winding squares at z=0 & z=40 -> full untwisted cube volume ~64000 mm^3
    auto* sqA = doc.addSketch(Plane(Point3(100, 0, 0), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    addRect(*sqA, -20, -20, 20, 20, false);
    auto* sqB = doc.addSketch(Plane(Point3(100, 0, 40), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    addRect(*sqB, -20, -20, 20, 20, true); // reversed winding!
    auto lfUntwist = std::make_unique<LoftFeature>(doc.nextObjectId());
    lfUntwist->setSectionSketches({sqA, sqB});
    expect(lfUntwist->recompute() && lfUntwist->isValid() &&
               std::abs(shapeVol(lfUntwist->shape()) - 64000.0) < 500.0,
           "S5.2: Auto-Untwist Connector prevents hourglass twist on reversed-winding square loft (~64000 mm^3)");

    // Guide Curve Loft: 2 circles R=15 at z=0 & z=60 + bowed guide curve peaking at x=25, z=30
    auto* c0 = doc.addSketch(Plane(Point3(0, 100, 0), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    c0->addCircle(c0->addPoint(0, 0), 15.0); c0->recompute();
    auto* c1 = doc.addSketch(Plane(Point3(0, 100, 60), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    c1->addCircle(c1->addPoint(0, 0), 15.0); c1->recompute();
    // Guide curve on XZ plane at y=100: (15, 0) -> (25, 30) -> (15, 60)
    auto* guide = doc.addSketch(Plane(Point3(0, 100, 0), Vector3(0, -1, 0), Vector3(1, 0, 0)));
    auto* gp0 = guide->addPoint(15, 0);
    auto* gp1 = guide->addPoint(25, 30);
    auto* gp2 = guide->addPoint(15, 60);
    guide->addLine(gp0, gp1); guide->addLine(gp1, gp2); guide->recompute();

    auto lfGuide = std::make_unique<LoftFeature>(doc.nextObjectId());
    lfGuide->setSectionSketches({c0, c1});
    lfGuide->setGuideSketches({guide});
    expect(lfGuide->recompute() && lfGuide->isValid() && BRepCheck_Analyzer(lfGuide->shape()).IsValid() == Standard_True,
           "S5.2: Loft with Guide Curve builds valid solid");
    const double cylVol = kPi * 15.0 * 15.0 * 60.0; // ~42411.5 mm^3
    expect(shapeVol(lfGuide->shape()) > cylVol * 1.15,
           "S5.2: Bowed Guide Curve expands Loft mid-section volume strictly above straight cylinder");
}

void testArcRibFastPreviewAndCancelReopenStability()
{
    PartDocument doc;
    // Build an L-bracket base solid on XZ plane extruded along Y=40mm:
    // L shape in XZ: (0,0)->(60,0)->(60,10)->(10,10)->(10,60)->(0,60)->(0,0)
    const Plane xzPl(Point3(0, 0, 0), Vector3(0, -1, 0), Vector3(1, 0, 0));
    auto* lSk = doc.addSketch(xzPl);
    auto* v0 = lSk->addPoint(0, 0); auto* v1 = lSk->addPoint(60, 0);
    auto* v2 = lSk->addPoint(60, 10); auto* v3 = lSk->addPoint(10, 10);
    auto* v4 = lSk->addPoint(10, 60); auto* v5 = lSk->addPoint(0, 60);
    lSk->addLine(v0, v1); lSk->addLine(v1, v2); lSk->addLine(v2, v3);
    lSk->addLine(v3, v4); lSk->addLine(v4, v5); lSk->addLine(v5, v0);
    lSk->recompute();

    auto base = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    base->setSketch(lSk);
    base->setDepth(40.0); // extends along -Y: y in [-40..0]
    auto* basePtr = base.get();
    doc.addFeature(std::move(base));
    doc.recompute();
    const double baseVol = shapeVol(basePtr->shape());
    expect(basePtr->isValid() && baseVol > 10000.0, "S5.3: L-bracket base solid built");

    // Draw an ARCHED open SketchArc rib on mid-plane y=-20 bridging from (10, 45) to (45, 10)
    const Plane midPl(Point3(0, -20, 0), Vector3(0, -1, 0), Vector3(1, 0, 0));
    auto* arcRibSk = doc.addSketch(midPl);
    auto* rc = arcRibSk->addPoint(10, 10);
    auto* rs = arcRibSk->addPoint(45, 10);
    auto* re = arcRibSk->addPoint(10, 45);
    arcRibSk->addArc(rc, rs, re);
    arcRibSk->recompute();

    auto rib = std::make_unique<RibFeature>(doc.nextObjectId());
    rib->setSketch(arcRibSk);
    rib->setTargetBody(basePtr);
    rib->setThicknessMm(6.0);
    rib->setExtrudeDir(RibExtrudeDir::ParallelToSketch);

    // Fast web-only preview returns non-null solid WITHOUT Boolean Fuse
    const TopoDS_Shape fastWeb = rib->buildPreviewWebShape();
    expect(!fastWeb.IsNull() && shapeVol(fastWeb) > 500.0,
           "S5.3: RibFeature::buildPreviewWebShape builds curved arc web preview fast without Boolean Fuse");

    auto* ribPtr = rib.get();
    doc.addFeature(std::move(rib));
    doc.recompute();
    expect(ribPtr->isValid() && BRepCheck_Analyzer(ribPtr->shape()).IsValid() == Standard_True &&
               shapeVol(ribPtr->shape()) > baseVol + 500.0,
           "S5.3: Curved SketchArc Rib fuses cleanly into L-bracket with strictly increased volume");

    // Repeated RibTool activate -> cancel -> activate (5 cycles) via InteractionCoordinator
    App::CommandRegistry reg;
    reg.registerTool([&doc]() { return std::make_unique<App::RibTool>(&doc); });
    QUndoStack undo;
    App::InteractionCoordinator coord(reg, &undo);
    bool allCyclesOk = true;
    for (int i = 0; i < 5; ++i) {
        if (!coord.activateTool(QStringLiteral("part.rib"))) { allCyclesOk = false; break; }
        auto* rt = dynamic_cast<App::RibTool*>(coord.activeTool());
        if (!rt || !rt->isReadyToPreview()) { allCyclesOk = false; break; }
        coord.handleEscape();
        if (coord.activeTool() != nullptr) { allCyclesOk = false; break; }
    }
    expect(allCyclesOk, "S5.3: RibTool activate -> cancel -> reopen stable across 5 repeated cycles");
}

void testPersistenceRoundTripB2S5()
{
    PartDocument doc;
    auto* pSk = doc.addSketch(Plane::XY());
    auto* a = pSk->addPoint(0, 0); auto* b = pSk->addPoint(80, 0);
    pSk->addLine(a, b); pSk->recompute();
    auto sw = std::make_unique<SweepFeature>(doc.nextObjectId());
    sw->setProfileMode(SweepProfileMode::CircularProfile);
    sw->setCircularDiameterMm(18.0);
    sw->setThinWallThicknessMm(2.5);
    sw->setPathSketch(pSk);
    doc.addFeature(std::move(sw));

    auto* s0 = doc.addSketch(Plane(Point3(0, 60, 0), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    addRect(*s0, -15, -15, 15, 15);
    auto* s1 = doc.addSketch(Plane(Point3(0, 60, 25), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    addRect(*s1, -25, -25, 25, 25);
    auto* s2 = doc.addSketch(Plane(Point3(0, 60, 50), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    addRect(*s2, -15, -15, 15, 15);
    auto lf = std::make_unique<LoftFeature>(doc.nextObjectId());
    lf->setSectionSketches({s0, s1, s2});
    lf->setStartConstraint(LoftEndConstraint::NormalToProfile);
    lf->setEndConstraint(LoftEndConstraint::NormalToProfile);
    lf->setConnectorPhaseOffsets({0.0, 0.0, 0.125});
    doc.addFeature(std::move(lf));
    doc.recompute();

    const QJsonObject json = ProjectSerializerV2::serializeToJson(doc);
    PartDocument restored;
    ProjectMetadataV2 meta;
    QString err;
    expect(ProjectSerializerV2::deserializeFromJson(json, restored, meta, QString(), &err),
           "S5.4: ProjectSerializerV2 round-trip for Circular Pipe Sweep & Enhanced 3-Section Loft succeeds");
    restored.recompute();

    bool okSw = false, okLf = false;
    for (const auto* f : restored.features()) {
        if (const auto* s = dynamic_cast<const SweepFeature*>(f)) {
            if (s->profileMode() == SweepProfileMode::CircularProfile &&
                std::abs(s->circularDiameterMm() - 18.0) < 1e-6 &&
                std::abs(s->thinWallThicknessMm() - 2.5) < 1e-6 && s->isValid()) okSw = true;
        }
        if (const auto* l = dynamic_cast<const LoftFeature*>(f)) {
            if (l->sectionSketches().size() == 3ULL &&
                l->startConstraint() == LoftEndConstraint::NormalToProfile &&
                l->connectorPhaseOffsets().size() == 3ULL && l->isValid()) okLf = true;
        }
    }
    expect(okSw && okLf, "S5.4: Restored document preserves Circular Pipe Sweep & 3-Section Enhanced Loft intact");
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testCircularPipe3DEdgeAndTightBendSweep();
    testLoft3PlusUntwistNormalAndGuide();
    testArcRibFastPreviewAndCancelReopenStability();
    testPersistenceRoundTripB2S5();

    if (g_failCount == 0) {
        std::cout << "\nALL B2-S5 SWEEP / LOFT / RIB TESTS PASSED!\n";
        return 0;
    }
    std::cerr << "\nB2-S5 FAILED: " << g_failCount << " assertion(s)\n";
    return 1;
}
