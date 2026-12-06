// tests/Unit/test_b2_s6_section_cap_and_e2e.cpp
// Stage B-2 Slice B2-S6 (B2-05d + Cross-Feature Stage B-2 E2E): Section View 3D Solid Cap (D3), Oblique Planes & Full E2E
#include "app/SectionCapPipeline.h"
#include "app/SolidRaycastHelper.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/HoleWizardHostOps.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/ReferenceDatumFeatures.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <gp_Pln.hxx>
#include <vtkPolyData.h>

#include <QCoreApplication>

#include <cmath>
#include <iostream>
#include <memory>

using namespace TubeCAD;
using namespace TubeCAD::Model;
using namespace TubeCAD::Geometry;
using namespace TubeCAD::AppShell;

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

void addRect(Sketch& sk, double x0, double y0, double x1, double y1)
{
    auto* p0 = sk.addPoint(x0, y0);
    auto* p1 = sk.addPoint(x1, y0);
    auto* p2 = sk.addPoint(x1, y1);
    auto* p3 = sk.addPoint(x0, y1);
    sk.addLine(p0, p1); sk.addLine(p1, p2); sk.addLine(p2, p3); sk.addLine(p3, p0);
    sk.recompute();
}

void testSolidAndHollowSectionCapAndOpenMeshSkip()
{
    // 1. Solid 40x40x20 box sliced at z=10 -> exact cap area = 1600 mm^2
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, 0.0), 40.0, 40.0, 20.0).Shape();
    vtkSmartPointer<vtkPolyData> lines;
    auto cap = SectionCapPipeline::buildCombinedSectionCaps(
        nullptr, {box}, {20.0, 20.0, 10.0}, {0.0, 0.0, 1.0}, &lines);
    const double boxCapArea = SectionCapPipeline::computePolyDataSurfaceAreaMm2(cap);
    expect(cap && cap->GetNumberOfPolys() >= 2 && std::abs(boxCapArea - 1600.0) < 15.0,
           "S6.1: Solid 40x40x20 box Section Cap area matches 1600 mm^2");
    expect(lines && lines->GetNumberOfLines() > 0, "S6.1: Section outline contour lines generated");

    // 2. Hollow circular tube (OD=40, wall=5 -> R_out=20, R_in=15, L=60) sliced at x=30 -> annular cap area = pi*(20^2 - 15^2) = 549.78 mm^2
    PartDocument doc;
    auto* pathSk = doc.addSketch(Plane::XY());
    auto* a = pathSk->addPoint(0.0, 0.0);
    auto* b = pathSk->addPoint(60.0, 0.0);
    pathSk->addLine(a, b);
    pathSk->recompute();
    auto pipe = std::make_unique<SweepFeature>(doc.nextObjectId());
    pipe->setProfileMode(SweepProfileMode::CircularProfile);
    pipe->setCircularDiameterMm(40.0);
    pipe->setThinWallThicknessMm(5.0);
    pipe->setPathSketch(pathSk);
    auto* pipePtr = pipe.get();
    doc.addFeature(std::move(pipe));
    doc.recompute();
    expect(pipePtr->isValid(), "S6.2: Hollow pipe OD=40 t=5 built for annular section cap test");

    auto tubeCap = SectionCapPipeline::buildCombinedSectionCaps(
        &doc, {}, {30.0, 0.0, 0.0}, {1.0, 0.0, 0.0});
    const double tubeCapArea = SectionCapPipeline::computePolyDataSurfaceAreaMm2(tubeCap);
    const double expAnnulus = kPi * (400.0 - 225.0); // 549.78 mm^2
    expect(tubeCap && tubeCap->GetNumberOfPolys() >= 10 &&
               std::abs(tubeCapArea - expAnnulus) / expAnnulus < 0.04,
           "S6.2: Hollow pipe Section Cap triangulates annular wall cleanly without filling inner bore (~550 mm^2)");

    // 3. Oblique Pitch 45 deg plane through box center (20,20,10) -> diagonal area = 40 * 20 * sqrt(2) = 1131.37 mm^2
    const Plane boxCenterPl(Point3(20.0, 20.0, 10.0), Vector3(0.0, 0.0, 1.0), Vector3(1.0, 0.0, 0.0));
    const Plane oblique = SectionCapPipeline::computeOrientedSectionPlane(boxCenterPl, 0.0, 45.0, 0.0, false);
    const Eigen::Vector3d obO(oblique.origin().x(), oblique.origin().y(), oblique.origin().z());
    const Eigen::Vector3d obN(oblique.normal().x(), oblique.normal().y(), oblique.normal().z());
    expect(std::abs(obN.dot(Eigen::Vector3d::UnitZ()) - std::cos(kPi / 4.0)) < 1e-4,
           "S6.3: computeOrientedSectionPlane Pitch 45 deg produces exact tilted normal");
    auto obCap = SectionCapPipeline::buildCombinedSectionCaps(nullptr, {box}, obO, obN);
    const double obArea = SectionCapPipeline::computePolyDataSurfaceAreaMm2(obCap);
    const double expObArea = 40.0 * 20.0 * std::sqrt(2.0);
    expect(obCap && obCap->GetNumberOfPolys() >= 2 && std::abs(obArea - expObArea) / expObArea < 0.03,
           "S6.3: Oblique 45 deg plane Section Cap produces exact diagonal area (~1131 mm^2)");

    // 4. Decision D3 open-sheet/STL guard: open non-solid face produces ZERO cap polygons
    const TopoDS_Shape openSheet = BRepBuilderAPI_MakeFace(gp_Pln(gp_Pnt(0, 0, 0), gp_Dir(0, 1, 0)), -20, 20, -20, 20).Shape();
    auto openCap = SectionCapPipeline::buildCombinedSectionCaps(nullptr, {openSheet}, {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0});
    expect(openCap && openCap->GetNumberOfPolys() == 0,
           "S6.4: Open non-solid sheet/mesh skipped cleanly (0 spurious cap triangles per D3)");
}

void testStageB2FullEndToEndAndVerifier()
{
    Workspace::CadWorkspaceDocument ws;
    auto& doc = ws.partDocument();

    // 1. Extrude Boss with 5 deg outward draft
    auto* baseSk = doc.addSketch(Plane::XY());
    addRect(*baseSk, 0.0, 0.0, 100.0, 60.0);
    auto base = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    base->setSketch(baseSk);
    base->setDepth(12.0);
    base->setDraftAngle(5.0);
    base->setDraftOutward(true);
    auto* basePtr = base.get();
    doc.addFeature(std::move(base));
    doc.recompute();

    // 2. Parametric Offset Plane from top face of Extrude
    BRepFaceRayHit topHit;
    expect(raycastSolidBodyDetailed(basePtr->shape(), {50.0, 30.0, 100.0}, {0.0, 0.0, -1.0}, 1, basePtr->id(), 0, basePtr->shapeHistory(), topHit),
           "S6.5: B-Rep top face picked on drafted Extrude");
    DatumRefInput faceRef;
    faceRef.kind = DatumRefKind::PlanarFace;
    faceRef.sourceFeatureId = basePtr->id();
    faceRef.topoRef = topHit.faceRef;
    faceRef.plane = Plane(Point3(50.0, 30.0, 12.0), Vector3(0.0, 0.0, 1.0));
    auto rp = std::make_unique<ReferencePlaneFeature>(doc.nextObjectId());
    rp->setName(QStringLiteral("TopOffset15"));
    rp->setMode(RefPlaneMode::Offset);
    rp->setReferences({faceRef});
    rp->setOffsetMm(15.0);
    doc.addFeature(std::move(rp));
    doc.recompute();

    // 3. Face-Hosted M8 ISO 273 Hole Wizard on base top face
    HoleHostSupport hs;
    hs.valid = true;
    hs.hostFaceRef = topHit.faceRef;
    hs.refNormalWorld = {0.0, 0.0, 1.0};
    hs.refUAxisWorld = {1.0, 0.0, 0.0};
    auto hole = std::make_unique<HoleWizardFeature>(doc.nextObjectId());
    hole->setTargetBody(basePtr);
    hole->setBoltSize(QStringLiteral("M8"));
    hole->setClearanceFit(HoleClearanceFit::Normal);
    hole->setThroughAll(true);
    hole->setHostSupport(hs);
    hole->setPositionMode(HolePositionMode::FaceUV);
    hole->setLocalUVPositions({{-25.0, 0.0}, {25.0, 0.0}});
    auto* holePtr = hole.get();
    doc.addFeature(std::move(hole));
    doc.recompute();

    // 4. CutExtrude ThroughAll (1-Dir) centered slot
    auto* cutSk = doc.addSketch(Plane(Point3(0, 0, 12), Vector3(0, 0, 1), Vector3(1, 0, 0)));
    addRect(*cutSk, 42.0, 22.0, 58.0, 38.0);
    auto cut = std::make_unique<CutExtrudeFeature>(doc.nextObjectId());
    cut->setSketch(cutSk);
    cut->setTargetBody(holePtr);
    cut->setEndCondition(CutEndCondition::ThroughAll);
    cut->setFlipDirection(true);
    auto* cutPtr = cut.get();
    doc.addFeature(std::move(cut));
    doc.recompute();

    expect(basePtr->isValid() && holePtr->isValid() && cutPtr->isValid(),
           "S6.5: Combined Stage B-2 part (Drafted Extrude + Parametric Plane + Face-Hosted Holes + 1-Dir Cut) valid");

    // 5. Full .tcproj v2/v3 save -> reload -> VerifierLoop PHA-1 PASS + Section Cap valid!
    const QJsonObject saved = ProjectSerializerV2::serializeToJson(doc);
    Workspace::CadWorkspaceDocument restoredWs;
    ProjectMetadataV2 meta;
    QString err;
    expect(ProjectSerializerV2::deserializeFromJson(saved, restoredWs.partDocument(), meta, QString(), &err),
           "S6.5: Full Stage B-2 E2E project round-trip deserializes cleanly");
    restoredWs.partDocument().recompute();

    Workspace::VerifyOptions vopt;
    vopt.checkStlClearance = false;
    const auto rep = Workspace::VerifierLoop::evaluateWorkspace(restoredWs, vopt);
    expect(rep.pha1Passed && rep.geometryValid,
           "S6.5: VerifierLoop PHA-1 PASSES on reloaded Stage B-2 E2E workspace");

    auto e2eCap = SectionCapPipeline::buildCombinedSectionCaps(
        &restoredWs.partDocument(), {}, {50.0, 30.0, 6.0}, {0.0, 0.0, 1.0});
    expect(e2eCap && e2eCap->GetNumberOfPolys() >= 4 &&
               SectionCapPipeline::computePolyDataSurfaceAreaMm2(e2eCap) > 3000.0,
           "S6.5: Section Cap cleanly slices reloaded E2E part with bolt holes & slot cutout");
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testSolidAndHollowSectionCapAndOpenMeshSkip();
    testStageB2FullEndToEndAndVerifier();

    if (g_failCount == 0) {
        std::cout << "\nALL B2-S6 SECTION CAP & STAGE B-2 E2E TESTS PASSED!\n";
        return 0;
    }
    std::cerr << "\nB2-S6 FAILED: " << g_failCount << " assertion(s)\n";
    return 1;
}
