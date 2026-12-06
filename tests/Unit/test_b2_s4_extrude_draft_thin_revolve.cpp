// tests/Unit/test_b2_s4_extrude_draft_thin_revolve.cpp
// Stage B-2 Slice B2-S4 (B2-04): Extrude UpToBody Flip, Draft Angle, Thin Feature, Revolve, Camera Transition
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeDraftAndThinOps.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/RevolveTool.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>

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
    return p.Mass();
}

void addRect(Sketch& sk, double x0, double y0, double x1, double y1)
{
    auto* p0 = sk.addPoint(x0, y0);
    auto* p1 = sk.addPoint(x1, y0);
    auto* p2 = sk.addPoint(x1, y1);
    auto* p3 = sk.addPoint(x0, y1);
    sk.addLine(p0, p1);
    sk.addLine(p1, p2);
    sk.addLine(p2, p3);
    sk.addLine(p3, p0);
    sk.recompute();
}

void testUpToBodyFlipDirection()
{
    PartDocument doc;
    auto* sk = doc.addSketch(Plane::XY());
    addRect(*sk, 10.0, 10.0, 30.0, 30.0);

    // Stopper slab sits on the NEGATIVE Z side: z in [-50, -30]
    const TopoDS_Shape stopper = BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, -50.0), 60.0, 60.0, 20.0).Shape();

    auto extNoFlip = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    extNoFlip->setSketch(sk);
    extNoFlip->setDirectionMode(ExtrudeDirection::UpToBody);
    extNoFlip->setUpToBodyShape(stopper);
    extNoFlip->setFlipDirection(false);
    expect(!extNoFlip->recompute(), "S4.1: UpToBody without flip rejects stopper on -Z side");

    auto extFlip = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    extFlip->setSketch(sk);
    extFlip->setDirectionMode(ExtrudeDirection::UpToBody);
    extFlip->setUpToBodyShape(stopper);
    extFlip->setFlipDirection(true);
    auto* ptr = extFlip.get();
    doc.addFeature(std::move(extFlip));
    doc.recompute();

    expect(ptr->isValid() && BRepCheck_Analyzer(ptr->shape()).IsValid() == Standard_True,
           "S4.1: UpToBody WITH Flip Direction succeeds on -Z stopper");
    Bnd_Box bb; BRepBndLib::Add(ptr->shape(), bb);
    double x0, y0, z0, x1, y1, z1; bb.Get(x0, y0, z0, x1, y1, z1);
    expect(std::abs(z0 - (-30.0)) < 1e-2 && std::abs(z1) < 1e-2 && std::abs(shapeVol(ptr->shape()) - 12000.0) < 5.0,
           "S4.1: UpToBody flipped prism spans z=[-30..0] with exact volume 12000 mm^3");
}

void testDraftAngleInwardOutwardAndApexGuard()
{
    PartDocument doc;
    auto* sk = doc.addSketch(Plane::XY());
    addRect(*sk, 0.0, 0.0, 40.0, 40.0);

    const double h = 20.0;
    const double d = h * std::tan(10.0 * kPi / 180.0);
    const double a0 = 40.0 * 40.0;
    const double sIn = 40.0 - 2.0 * d;
    const double aIn = sIn * sIn;
    const double expectedVolIn = (h / 3.0) * (a0 + aIn + std::sqrt(a0 * aIn));

    auto extIn = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    extIn->setSketch(sk);
    extIn->setDepth(h);
    extIn->setDraftAngle(10.0);
    extIn->setDraftOutward(false);
    expect(extIn->recompute() && extIn->isValid() && BRepCheck_Analyzer(extIn->shape()).IsValid() == Standard_True,
           "S4.2: Extrude 10 deg inward draft builds valid B-Rep frustum");
    const double volIn = shapeVol(extIn->shape());
    expect(std::abs(volIn - expectedVolIn) / expectedVolIn < 0.01 && volIn < 32000.0,
           "S4.2: Inward 10 deg draft volume matches frustum formula (< 32000 mm^3)");

    const double sOut = 40.0 + 2.0 * d;
    const double aOut = sOut * sOut;
    const double expectedVolOut = (h / 3.0) * (a0 + aOut + std::sqrt(a0 * aOut));
    auto extOut = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    extOut->setSketch(sk);
    extOut->setDepth(h);
    extOut->setDraftAngle(10.0);
    extOut->setDraftOutward(true);
    expect(extOut->recompute() && extOut->isValid() && BRepCheck_Analyzer(extOut->shape()).IsValid() == Standard_True,
           "S4.2: Extrude 10 deg outward draft builds valid B-Rep frustum");
    const double volOut = shapeVol(extOut->shape());
    expect(std::abs(volOut - expectedVolOut) / expectedVolOut < 0.01 && volOut > 32000.0,
           "S4.2: Outward 10 deg draft volume matches frustum formula (> 32000 mm^3)");

    // Apex collapse guard: 10x10 square extruded 50mm with 30 deg inward draft -> collapses
    auto* skSmall = doc.addSketch(Plane::XY());
    addRect(*skSmall, 0.0, 0.0, 10.0, 10.0);
    auto extBad = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    extBad->setSketch(skSmall);
    extBad->setDepth(50.0);
    extBad->setDraftAngle(30.0);
    extBad->setDraftOutward(false);
    expect(!extBad->recompute() && extBad->errorMessage().contains(QStringLiteral("ERR_DRAFT_APEX_COLLAPSE")),
           "S4.2: Excessive inward draft triggers ERR_DRAFT_APEX_COLLAPSE cleanly");
}

void testThinFeatureExtrudeAndAutoEnableD4()
{
    PartDocument doc;
    // Open L-shape sketch: (0,0) -> (50,0) -> (50,30)
    auto* skOpen = doc.addSketch(Plane::XY());
    auto* a = skOpen->addPoint(0.0, 0.0);
    auto* b = skOpen->addPoint(50.0, 0.0);
    auto* c = skOpen->addPoint(50.0, 30.0);
    skOpen->addLine(a, b);
    skOpen->addLine(b, c);
    skOpen->recompute();
    expect(!skOpen->isClosed() && ExtrudeDraftAndThinOps::sketchHasOpenGeometry(*skOpen),
           "S4.3: Open L-shape sketch detected as open geometry");

    // Decision D4: ExtrudeCutTool auto-enables Thin Feature (MidPlane, 2mm) on open sketch
    App::ExtrudeCutTool tool(&doc, false);
    App::ToolContext ctx;
    tool.onActivate(ctx);
    expect(tool.isReadyToPreview(), "S4.3: ExtrudeCutTool auto-enables Thin Feature (D4) and isReadyToPreview on open L-sketch");
    bool isCut = true;
    const TopoDS_Shape prev = tool.buildPreviewShape(isCut);
    expect(!isCut && !prev.IsNull() && BRepCheck_Analyzer(prev).IsValid() == Standard_True,
           "S4.3: Open L-sketch Thin Extrude preview builds valid solid");

    QUndoStack undo;
    auto cmd = tool.commit();
    expect(cmd != nullptr, "S4.3: Open L-sketch Thin Extrude commits cleanly");
    undo.push(cmd.release());
    auto* extThin = dynamic_cast<ExtrudeFeature*>(doc.features().back());
    expect(extThin && extThin->isValid() && extThin->thinFeatureSpec().enabled &&
               std::abs(shapeVol(extThin->shape()) - 3200.0) < 120.0,
           "S4.3: Committed L-wall solid (50+30 x 2 x 20mm) has expected volume ~3200 mm^3");

    // Closed rectangle Thin Feature (hollow wall tube)
    auto* skClosed = doc.addSketch(Plane::XY());
    addRect(*skClosed, 0.0, 0.0, 40.0, 40.0);
    auto extHollow = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    extHollow->setSketch(skClosed);
    extHollow->setDepth(20.0);
    ThinFeatureSpec hollowSpec;
    hollowSpec.enabled = true;
    hollowSpec.mode = ThinDirectionMode::OneDirection;
    hollowSpec.thickness1Mm = 3.0;
    hollowSpec.reverseDirection = true; // inward -> 40x40 minus 34x34 = 444 mm^2
    extHollow->setThinFeatureSpec(hollowSpec);
    expect(extHollow->recompute() && extHollow->isValid() &&
               std::abs(shapeVol(extHollow->shape()) - 8880.0) < 25.0,
           "S4.3: Closed-profile Thin Extrude builds hollow wall (vol ~8880 mm^3)");

    // Open arc self-intersection guard (R=5 mm, MidPlane T=12 mm -> half=6 >= 5)
    auto* skArc = doc.addSketch(Plane::XY());
    auto* cc = skArc->addPoint(0.0, 0.0);
    auto* s0 = skArc->addPoint(5.0, 0.0);
    auto* s1 = skArc->addPoint(0.0, 5.0);
    skArc->addArc(cc, s0, s1);
    skArc->recompute();
    auto extArcBad = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    extArcBad->setSketch(skArc);
    extArcBad->setDepth(10.0);
    ThinFeatureSpec thickSpec;
    thickSpec.enabled = true;
    thickSpec.mode = ThinDirectionMode::MidPlane;
    thickSpec.thickness1Mm = 12.0;
    extArcBad->setThinFeatureSpec(thickSpec);
    expect(!extArcBad->recompute() && extArcBad->errorMessage().contains(QStringLiteral("ERR_THIN_SELF_INTERSECT")),
           "S4.3: Thin offset >= arc radius triggers ERR_THIN_SELF_INTERSECT cleanly");
}

void testThinRevolveAngle2MergeAndPersistence()
{
    PartDocument doc;
    // Open vertical line at x=20, y=[0..30] revolved 360 around Sketch Y axis with MidPlane 2mm wall
    auto* sk = doc.addSketch(Plane::XY());
    auto* p0 = sk->addPoint(20.0, 0.0);
    auto* p1 = sk->addPoint(20.0, 30.0);
    sk->addLine(p0, p1);
    sk->recompute();

    auto rev = std::make_unique<RevolveFeature>(doc.nextObjectId());
    rev->setSketch(sk);
    rev->useSketchYAxis();
    rev->setAngle(360.0);
    ThinFeatureSpec ts;
    ts.enabled = true;
    ts.mode = ThinDirectionMode::MidPlane;
    ts.thickness1Mm = 2.0;
    rev->setThinFeatureSpec(ts);
    auto* revPtr = rev.get();
    doc.addFeature(std::move(rev));
    doc.recompute();

    const double expectedHollowCyl = kPi * (21.0 * 21.0 - 19.0 * 19.0) * 30.0; // 7539.82 mm^3
    expect(revPtr->isValid() && BRepCheck_Analyzer(revPtr->shape()).IsValid() == Standard_True &&
               std::abs(shapeVol(revPtr->shape()) - expectedHollowCyl) < 20.0,
           "S4.4: Open-line Thin Revolve builds valid hollow cylinder (~7540 mm^3)");

    // Partial revolve with Angle1=90 + Angle2=45 -> 135 deg total
    auto revPart = std::make_unique<RevolveFeature>(doc.nextObjectId());
    revPart->setSketch(sk);
    revPart->useSketchYAxis();
    revPart->setAngle(90.0);
    revPart->setAngle2(45.0);
    revPart->setThinFeatureSpec(ts);
    expect(revPart->recompute() && revPart->isValid() &&
               std::abs(shapeVol(revPart->shape()) - expectedHollowCyl * (135.0 / 360.0)) < 15.0,
           "S4.4: Revolve Angle1=90 + Angle2=45 builds exact 135-deg sweep");

    // Axis-crossing guard for Thin Revolve
    auto* skCross = doc.addSketch(Plane::XY());
    auto* q0 = skCross->addPoint(-5.0, 10.0);
    auto* q1 = skCross->addPoint(15.0, 10.0);
    skCross->addLine(q0, q1);
    skCross->recompute();
    auto revBad = std::make_unique<RevolveFeature>(doc.nextObjectId());
    revBad->setSketch(skCross);
    revBad->useSketchYAxis();
    revBad->setAngle(360.0);
    revBad->setThinFeatureSpec(ts);
    expect(!revBad->recompute() && revBad->errorMessage().contains(QStringLiteral("ERR_THIN_REVOLVE_AXIS_CROSS")),
           "S4.4: Thin Revolve crossing axis rejected with ERR_THIN_REVOLVE_AXIS_CROSS");

    // Persistence round-trip (.tcproj v2/v3) for Extrude (Draft+Thin) & Revolve (Thin+Angle2)
    auto* skRect = doc.addSketch(Plane::XY());
    addRect(*skRect, 0.0, 0.0, 30.0, 30.0);
    auto extSave = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    extSave->setSketch(skRect);
    extSave->setDepth(15.0);
    extSave->setDraftAngle(8.0);
    extSave->setDraftOutward(true);
    doc.addFeature(std::move(extSave));
    doc.recompute();

    const QJsonObject json = ProjectSerializerV2::serializeToJson(doc);
    PartDocument restored;
    ProjectMetadataV2 meta;
    QString err;
    expect(ProjectSerializerV2::deserializeFromJson(json, restored, meta, QString(), &err),
           "S4.5: ProjectSerializerV2 round-trip for Draft/Thin Extrude & Thin Revolve succeeds");
    restored.recompute();
    bool foundDraft = false, foundThinRev = false;
    for (const auto* f : restored.features()) {
        if (const auto* e = dynamic_cast<const ExtrudeFeature*>(f)) {
            if (std::abs(e->draftAngle() - 8.0) < 1e-6 && e->draftOutward() && e->isValid()) foundDraft = true;
        }
        if (const auto* r = dynamic_cast<const RevolveFeature*>(f)) {
            if (r->thinFeatureSpec().enabled && std::abs(r->thinFeatureSpec().thickness1Mm - 2.0) < 1e-6 && r->isValid()) foundThinRev = true;
        }
    }
    expect(foundDraft && foundThinRev, "S4.5: Restored document preserves Draft Outward & Thin Revolve intact");
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testUpToBodyFlipDirection();
    testDraftAngleInwardOutwardAndApexGuard();
    testThinFeatureExtrudeAndAutoEnableD4();
    testThinRevolveAngle2MergeAndPersistence();

    if (g_failCount == 0) {
        std::cout << "\nALL B2-S4 EXTRUDE DRAFT / THIN / REVOLVE TESTS PASSED!\n";
        return 0;
    }
    std::cerr << "\nB2-S4 FAILED: " << g_failCount << " assertion(s)\n";
    return 1;
}
