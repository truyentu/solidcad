// tests/Unit/test_p0_dfm_hardening.cpp
// Phase P0-3 Headless Geometric TDD (Positive + 3 Negative Controls + Anti-False-Positive):
//   (1) Universal Cylindrical Bolt-Hole DIN 3124 Check (catches ExtrudeCut M8 hole blocked by rib at 6mm, ignores 90-deg R4 fillet)
//   (2) Adaptive 2-Pass STL / Keepout Clearance (6.0 mm -> <= 2.0 mm in < 12 mm zone; catches 4mm thin tab collision & +5mm clearance violation)
//   (3) Class-A Structural TIG 360 Gate (0/24 blocked for Headtube Class-A vs default 4/24 Class-B backwards compatibility)

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/TubeCore/TubeDfmClearance.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/ContractComplianceVerifier.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <QElapsedTimer>
#include <QFileInfo>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace TubeCAD;

namespace {

bool hasDiag(const Workspace::SandboxVerifyReport& rep, const QString& code)
{
    for (const auto& d : rep.diagnostics) {
        if (d.code == code) return true;
    }
    return false;
}

// Builds a closed STL keepout box mesh [x0, x1] x [y0, y1] x [z0, z1] with outward-pointing normals.
std::shared_ptr<const Scan::ImmutableRawMesh> makeClosedStlBox(
    double x0, double x1, double y0, double y1, double z0, double z1)
{
    std::vector<float> verts;
    auto quad = [&](Eigen::Vector3d a, Eigen::Vector3d b, Eigen::Vector3d c, Eigen::Vector3d d) {
        auto tri = [&](const Eigen::Vector3d& p, const Eigen::Vector3d& q, const Eigen::Vector3d& r) {
            verts.push_back(static_cast<float>(p.x())); verts.push_back(static_cast<float>(p.y())); verts.push_back(static_cast<float>(p.z()));
            verts.push_back(static_cast<float>(q.x())); verts.push_back(static_cast<float>(q.y())); verts.push_back(static_cast<float>(q.z()));
            verts.push_back(static_cast<float>(r.x())); verts.push_back(static_cast<float>(r.y())); verts.push_back(static_cast<float>(r.z()));
        };
        tri(a, b, c);
        tri(a, c, d);
    };
    const Eigen::Vector3d p000(x0, y0, z0), p100(x1, y0, z0), p110(x1, y1, z0), p010(x0, y1, z0);
    const Eigen::Vector3d p001(x0, y0, z1), p101(x1, y0, z1), p111(x1, y1, z1), p011(x0, y1, z1);
    quad(p000, p010, p110, p100); // -Z
    quad(p001, p101, p111, p011); // +Z
    quad(p000, p100, p101, p001); // -Y
    quad(p010, p011, p111, p110); // +Y
    quad(p000, p001, p011, p010); // -X
    quad(p100, p110, p111, p101); // +X
    return Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), {}, true);
}

void buildBatteryTrayWithExtrudeCutM8(Model::PartDocument& doc, bool addBlockingRibAt6mm)
{
    // Base plate 120 x 80 x 8 mm on XY plane (Z in [0, 8])
    auto* skPlate = doc.addSketch(Geometry::Plane::XY());
    auto* p0 = skPlate->addPoint(0.0, 0.0);
    auto* p1 = skPlate->addPoint(120.0, 0.0);
    auto* p2 = skPlate->addPoint(120.0, 80.0);
    auto* p3 = skPlate->addPoint(0.0, 80.0);
    skPlate->addLine(p0, p1); skPlate->addLine(p1, p2); skPlate->addLine(p2, p3); skPlate->addLine(p3, p0);

    auto extPlate = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    extPlate->setName(QStringLiteral("BatteryTrayPlate"));
    extPlate->setSketch(skPlate);
    extPlate->setDepth(8.0);
    Model::IFeature* plateRaw = extPlate.get();
    doc.addFeature(std::move(extPlate));
    doc.recompute();
    assert(plateRaw->isValid());

    // M8 clearance hole (Ø9.0 mm -> R=4.5 mm) created via CutExtrudeFeature (NOT HoleWizardFeature!)
    auto* skHole = doc.addSketch(Geometry::Plane(Geometry::Point3(0.0, 0.0, 8.0), Geometry::Vector3::unitZ()));
    skHole->addCircle(60.0, 40.0, 4.5);

    auto cutHole = std::make_unique<Model::CutExtrudeFeature>(doc.nextObjectId());
    cutHole->setName(QStringLiteral("M8ExtrudeCutHole"));
    cutHole->setSketch(skHole);
    cutHole->setTargetBody(plateRaw);
    cutHole->setThroughAll(true);
    cutHole->setFlipDirection(true); // cut in -Z through plate
    Model::IFeature* cutRaw = cutHole.get();
    doc.addFeature(std::move(cutHole));
    doc.recompute();
    assert(cutRaw->isValid());

    if (addBlockingRibAt6mm) {
        // Tall stiffener rib sitting 6.0 mm from hole center (X in [66, 74], Z in [8, 48]) -> blocks M8 DIN 3124 socket (R=11 mm)!
        auto* skRib = doc.addSketch(Geometry::Plane(Geometry::Point3(0.0, 0.0, 8.0), Geometry::Vector3::unitZ()));
        auto* r0 = skRib->addPoint(66.0, 5.0);
        auto* r1 = skRib->addPoint(74.0, 5.0);
        auto* r2 = skRib->addPoint(74.0, 75.0);
        auto* r3 = skRib->addPoint(66.0, 75.0);
        skRib->addLine(r0, r1); skRib->addLine(r1, r2); skRib->addLine(r2, r3); skRib->addLine(r3, r0);

        auto extRib = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        extRib->setName(QStringLiteral("StiffenerRib"));
        extRib->setSketch(skRib);
        extRib->setDepth(40.0);
        extRib->setMergeResult(false);
        doc.addFeature(std::move(extRib));
        doc.recompute();
    }
}

void testPositive_AllThreeDfmGatesClear()
{
    std::cout << "[P0-3 Positive] Clear ExtrudeCut M8 + Clear 10mm STL Keepout + Class-A Headtube TIG 360...\n";
    Workspace::CadWorkspaceDocument ws;

    // 1) Battery tray with clear M8 ExtrudeCut hole (Z in [0, 8])
    buildBatteryTrayWithExtrudeCutM8(ws.partDocument(), false);

    // 2) Keepout STL box 10.0 mm above the plate (Z in [18, 68]) -> clearance = 10.0 mm >= 5.0 mm required!
    auto stlMesh = makeClosedStlBox(20.0, 100.0, 15.0, 65.0, 18.0, 68.0);
    auto stlBvh = Scan::ScanBvh::build(stlMesh);
    ws.setRawScanResources(stlMesh, stlBvh);

    // 3) Class-A Headtube + clear notched Downtube junction far from STL keepout (X=400)
    TubeCore::CutWeldMemberSpec ht;
    ht.name = QStringLiteral("Headtube");
    ht.role = TubeCore::TubeRole::MainHoop;
    ht.startPoint = Eigen::Vector3d(400.0, 0.0, 0.0);
    ht.endPoint = Eigen::Vector3d(400.0, 0.0, 220.0);
    ht.outerDiameterMm = 48.0;
    ht.wallThicknessMm = 3.0;
    const int htId = ws.tubeAssembly().addCutWeldMember(ht);

    TubeCore::CutWeldMemberSpec br;
    br.name = QStringLiteral("Downtube");
    br.role = TubeCore::TubeRole::CrossBar;
    br.startPoint = Eigen::Vector3d(400.0, 0.0, 110.0);
    br.endPoint = Eigen::Vector3d(620.0, 0.0, 110.0);
    br.outerDiameterMm = 32.0;
    br.wallThicknessMm = 2.5;
    const int brId = ws.tubeAssembly().addCutWeldMember(br);
    assert(htId > 0 && brId > 0);

    TubeCore::NotchRequest nreq;
    nreq.branchId = brId;
    nreq.headerId = htId;
    nreq.wallMode = TubeCore::LaserWallMode::InnerDiameter;
    const auto nres = TubeCore::TubeNotchEngine::applyNotch(ws.tubeAssembly(), nreq);
    assert(nres.success);
    assert(ws.tubeAssembly().setNotchedShape(brId, nres.notchedShape, &nres.shapeHistory));

    Workspace::VerifyOptions opts;
    opts.minRequiredStlClearanceMm = 5.0;
    opts.stlSampleStepMm = 6.0;
    opts.adaptiveStlFineStepMm = 2.0;
    opts.classATigRoleKeywords = {QStringLiteral("Headtube"), QStringLiteral("SwingarmPivot"), QStringLiteral("ShockMount")};
    opts.maxAllowedClassATigBlockedPoints = 0;

    const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws, opts);
    assert(rep.geometryValid);
    assert(rep.dfmAllClear);
    assert(rep.wrenchCollisionCount == 0);
    assert(rep.stlCollisionCount == 0);
    assert(rep.tigBlockedJunctionCount == 0);
    assert(rep.minStlClearanceMm >= 9.5);
}

void testNegative1_ExtrudeCutBoltHoleWrenchCollisionAndFilletNoFalsePositive()
{
    std::cout << "[P0-3 Negative 1] ExtrudeCut M8 Blocked at 6mm -> DFM_WRENCH_COLLISION (+ R4 Fillet Anti-FP)...\n";
    // Negative: ExtrudeCut M8 hole blocked by stiffener rib at 6.0 mm
    {
        Workspace::CadWorkspaceDocument ws;
        buildBatteryTrayWithExtrudeCutM8(ws.partDocument(), true);
        const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws);
        assert(rep.geometryValid);
        assert(!rep.dfmAllClear);
        assert(rep.wrenchCollisionCount >= 1);
        assert(hasDiag(rep, QStringLiteral("DFM_WRENCH_COLLISION")));
    }

    // Anti-false-positive: L-bracket with R=4.0 mm (Ø8.0 mm!) 90-deg concave corner Fillet MUST NOT trigger DFM_WRENCH_COLLISION!
    {
        Workspace::CadWorkspaceDocument ws;
        auto* sk = ws.partDocument().addSketch(Geometry::Plane::XY());
        auto* p0 = sk->addPoint(0, 0); auto* p1 = sk->addPoint(80, 0); auto* p2 = sk->addPoint(80, 12);
        auto* p3 = sk->addPoint(12, 12); auto* p4 = sk->addPoint(12, 65); auto* p5 = sk->addPoint(0, 65);
        sk->addLine(p0, p1); sk->addLine(p1, p2); sk->addLine(p2, p3);
        sk->addLine(p3, p4); sk->addLine(p4, p5); sk->addLine(p5, p0);

        auto ext = std::make_unique<Model::ExtrudeFeature>(ws.partDocument().nextObjectId());
        ext->setName(QStringLiteral("LBracket"));
        ext->setSketch(sk);
        ext->setDepth(40.0);
        Model::IFeature* extRaw = ext.get();
        ws.partDocument().addFeature(std::move(ext));
        ws.partDocument().recompute();

        auto fil = std::make_unique<Model::FilletFeature>(ws.partDocument().nextObjectId());
        fil->setName(QStringLiteral("InnerR4Fillet"));
        fil->setBaseFeature(extRaw);
        fil->setRadius(4.0);
        fil->setFilletAllEdges(true);
        ws.partDocument().addFeature(std::move(fil));
        ws.partDocument().recompute();

        const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws);
        assert(rep.geometryValid);
        assert(rep.wrenchCollisionCount == 0);
        assert(!hasDiag(rep, QStringLiteral("DFM_WRENCH_COLLISION")));
    }
}

void testNegative2_AdaptiveStlClearanceThin4mmTab()
{
    std::cout << "[P0-3 Negative 2] Thin 4mm Tab Piercing & Violating +5mm Keepout -> DFM_STL_COLLISION (Adaptive 2mm)...\n";
    // STL keepout box sits at Z in [20, 60], X in [50, 150], Y in [50, 150]
    auto keepoutMesh = makeClosedStlBox(50.0, 150.0, 50.0, 150.0, 20.0, 60.0);
    auto keepoutBvh = Scan::ScanBvh::build(keepoutMesh);

    // 2A: Large plate far from keepout (Z in [0, 8]) + thin 4mm wide tab piercing into Z=20..24 inside keepout!
    {
        Workspace::CadWorkspaceDocument ws;
        BRepPrimAPI_MakeBox plate(gp_Pnt(0.0, 0.0, 0.0), 200.0, 200.0, 8.0);
        BRepPrimAPI_MakeBox thinTab(gp_Pnt(98.0, 98.0, 8.0), 4.0, 4.0, 16.0); // reaches Z=24 -> 4mm inside keepout!
        BRepAlgoAPI_Fuse fused(plate.Shape(), thinTab.Shape());
        fused.Build();
        assert(fused.IsDone() && BRepCheck_Analyzer(fused.Shape()).IsValid() == Standard_True);

        auto imp = std::make_unique<Model::ImportedBodyFeature>(ws.partDocument().nextObjectId());
        imp->setName(QStringLiteral("PlateWithThin4mmTab"));
        imp->setImportedShape(fused.Shape());
        ws.partDocument().addFeature(std::move(imp));
        ws.partDocument().recompute();
        ws.setRawScanResources(keepoutMesh, keepoutBvh);

        Workspace::VerifyOptions opts;
        opts.stlSampleStepMm = 6.0;
        opts.adaptiveStlThresholdMm = 12.0;
        opts.adaptiveStlFineStepMm = 2.0;
        opts.minRequiredStlClearanceMm = 5.0;
        const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws, opts);
        assert(rep.geometryValid);
        assert(!rep.dfmAllClear);
        assert(rep.stlCollisionCount > 0 || rep.minStlClearanceMm < 0.0);
        assert(hasDiag(rep, QStringLiteral("DFM_STL_COLLISION")));
    }

    // 2B: Same thin 4mm tab stopping at Z = 18.0 (+2.0 mm clearance < +5.0 mm required!) -> MUST FAIL positive clearance gate!
    {
        Workspace::CadWorkspaceDocument ws;
        BRepPrimAPI_MakeBox plate(gp_Pnt(0.0, 0.0, 0.0), 200.0, 200.0, 8.0);
        BRepPrimAPI_MakeBox thinTab(gp_Pnt(98.0, 98.0, 8.0), 4.0, 4.0, 10.0); // top at Z=18 -> 2.0mm below keepout Z=20!
        BRepAlgoAPI_Fuse fused(plate.Shape(), thinTab.Shape());
        fused.Build();
        assert(fused.IsDone());

        auto imp = std::make_unique<Model::ImportedBodyFeature>(ws.partDocument().nextObjectId());
        imp->setName(QStringLiteral("PlateWithNear4mmTab"));
        imp->setImportedShape(fused.Shape());
        ws.partDocument().addFeature(std::move(imp));
        ws.partDocument().recompute();
        ws.setRawScanResources(keepoutMesh, keepoutBvh);

        Workspace::VerifyOptions opts;
        opts.stlSampleStepMm = 6.0;
        opts.adaptiveStlThresholdMm = 12.0;
        opts.adaptiveStlFineStepMm = 2.0;
        opts.minRequiredStlClearanceMm = 5.0;
        const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws, opts);
        assert(rep.geometryValid);
        assert(!rep.dfmAllClear);
        assert(rep.minStlClearanceMm <= 2.5);
        assert(hasDiag(rep, QStringLiteral("DFM_STL_COLLISION")));
    }
}

void testNegative3_ClassATig360StrictGateVsBackwardsCompatibleClassB()
{
    std::cout << "[P0-3 Negative 3] Class-A Headtube TIG 360 (1..4/24 blocked -> FAIL Class-A, PASS default Class-B)...\n";
    Workspace::CadWorkspaceDocument ws;

    TubeCore::CutWeldMemberSpec ht;
    ht.name = QStringLiteral("Headtube");
    ht.role = TubeCore::TubeRole::MainHoop;
    ht.startPoint = Eigen::Vector3d(0.0, 0.0, -140.0);
    ht.endPoint = Eigen::Vector3d(0.0, 0.0, 140.0);
    ht.outerDiameterMm = 48.0;
    ht.wallThicknessMm = 3.0;
    const int htId = ws.tubeAssembly().addCutWeldMember(ht);

    TubeCore::CutWeldMemberSpec br;
    br.name = QStringLiteral("Downtube");
    br.role = TubeCore::TubeRole::CrossBar;
    br.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
    br.endPoint = Eigen::Vector3d(240.0, 0.0, 0.0);
    br.outerDiameterMm = 32.0;
    br.wallThicknessMm = 2.5;
    const int brId = ws.tubeAssembly().addCutWeldMember(br);
    assert(htId > 0 && brId > 0);

    TubeCore::NotchRequest nreq;
    nreq.branchId = brId;
    nreq.headerId = htId;
    nreq.wallMode = TubeCore::LaserWallMode::InnerDiameter;
    const auto nres = TubeCore::TubeNotchEngine::applyNotch(ws.tubeAssembly(), nreq);
    assert(nres.success);
    assert(ws.tubeAssembly().setNotchedShape(brId, nres.notchedShape, &nres.shapeHistory));

    // Place an obstacle tube parallel to +Y/+X near the +Y side of the Headtube-Downtube weld seam
    // so it blocks 1..4 of 24 TIG points across all candidate beta angles [45..75 deg] (the blind spot of old maxAllowed=4).
    int obsId = -1;
    int verifiedBlocked = 0;
    for (double yPos : {42.0, 38.0, 35.0, 32.0, 29.0, 26.0}) {
        if (obsId > 0) ws.tubeAssembly().removeMember(obsId);
        TubeCore::CutWeldMemberSpec obs;
        obs.name = QStringLiteral("AuxBracketTube");
        obs.role = TubeCore::TubeRole::Custom;
        obs.startPoint = Eigen::Vector3d(28.0, yPos, -15.0);
        obs.endPoint = Eigen::Vector3d(70.0, yPos + 55.0, -15.0);
        obs.outerDiameterMm = 24.0;
        obs.wallThicknessMm = 2.0;
        obsId = ws.tubeAssembly().addCutWeldMember(obs);
        assert(obsId > 0);

        const auto* mBr = ws.tubeAssembly().member(brId);
        const auto* mHt = ws.tubeAssembly().member(htId);
        const auto* mObs = ws.tubeAssembly().member(obsId);
        const auto tig = TubeCore::TigTorchClearanceChecker::checkJunction(
            *mBr, *mHt, nullptr, {mObs->activeShape()}, TubeCore::TigTorchSpec{});
        if (tig.valid && tig.blockedCount >= 1 && tig.blockedCount <= 4) {
            verifiedBlocked = tig.blockedCount;
            break;
        }
    }
    assert(verifiedBlocked >= 1 && verifiedBlocked <= 4);
    std::cout << "  Verified obstacle blocks " << verifiedBlocked << "/24 TIG seam points.\n";

    // Default Class-B options (maxAllowed = 4, no Class-A keywords) -> MUST still PASS (zero regression for 81 tests!)
    {
        Workspace::VerifyOptions defaultOpts;
        const auto repB = Workspace::VerifierLoop::evaluateWorkspace(ws, defaultOpts);
        assert(repB.geometryValid);
        assert(repB.tigBlockedJunctionCount == 0);
        assert(!hasDiag(repB, QStringLiteral("DFM_TIG_TORCH_BLOCKED")));
    }

    // Class-A strict 360° options (Headtube -> 0/24 blocked allowed) -> MUST FAIL with DFM_TIG_TORCH_BLOCKED!
    {
        Workspace::VerifyOptions classAOpts;
        classAOpts.classATigRoleKeywords = {QStringLiteral("Headtube")};
        classAOpts.maxAllowedClassATigBlockedPoints = 0;
        const auto repA = Workspace::VerifierLoop::evaluateWorkspace(ws, classAOpts);
        assert(repA.geometryValid);
        assert(!repA.dfmAllClear);
        assert(repA.tigBlockedJunctionCount >= 1);
        assert(hasDiag(repA, QStringLiteral("DFM_TIG_TORCH_BLOCKED")));
    }
}

void testAdversarial_CoaxialMixedHoles_LongFaceSubdivision_ScaledScan_AndContractClearance()
{
    std::cout << "[P0-3 Adversarial] Coaxial HoleWizard+Blocked ExtrudeCut + 450mm Long Face + Scaled Scan + Contract MinClr...\n";

    // A: U-bracket with clear HoleWizard M10 on top flange (Z=60..70, depth=12) + coaxial ExtrudeCut M10 on bottom flange (Z=0..10)
    //    blocked by a rib 6 mm from bottom hole on -Z side -> MUST catch DFM_WRENCH_COLLISION!
    {
        Workspace::CadWorkspaceDocument ws;
        BRepPrimAPI_MakeBox botFlange(gp_Pnt(0, 0, 0), 100, 80, 10);
        BRepPrimAPI_MakeBox topFlange(gp_Pnt(0, 0, 60), 100, 80, 10);
        BRepPrimAPI_MakeBox backWeb(gp_Pnt(0, 0, 0), 12, 80, 70);
        BRepAlgoAPI_Fuse u1(botFlange.Shape(), backWeb.Shape()); u1.Build();
        BRepAlgoAPI_Fuse u2(u1.Shape(), topFlange.Shape()); u2.Build();
        BRepPrimAPI_MakeCylinder botCyl(gp_Ax2(gp_Pnt(60, 40, -2), gp_Dir(0, 0, 1)), 5.5, 14.0);
        BRepAlgoAPI_Cut uWithBotHole(u2.Shape(), botCyl.Shape()); uWithBotHole.Build();
        assert(uWithBotHole.IsDone() && BRepCheck_Analyzer(uWithBotHole.Shape()).IsValid() == Standard_True);

        auto impU = std::make_unique<Model::ImportedBodyFeature>(ws.partDocument().nextObjectId());
        impU->setName(QStringLiteral("UBracket"));
        impU->setImportedShape(uWithBotHole.Shape());
        Model::IFeature* uRaw = impU.get();
        ws.partDocument().addFeature(std::move(impU));
        ws.partDocument().recompute();

        auto hw = std::make_unique<Model::HoleWizardFeature>(ws.partDocument().nextObjectId());
        hw->setName(QStringLiteral("TopFlangeHoleWizardM10"));
        hw->setTargetBody(uRaw);
        hw->setBoltSize(QStringLiteral("M10"));
        hw->setHoleType(Model::HoleType::Counterbore);
        hw->setEntryPoint(Eigen::Vector3d(60.0, 40.0, 70.0));
        hw->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
        hw->setThroughAll(false);
        hw->setDepth(12.0);
        ws.partDocument().addFeature(std::move(hw));

        // Blocking wall 6 mm from bottom hole center underneath bottom flange (Z in [-35, 0], X in [66, 76])
        auto blocker = std::make_unique<Model::ImportedBodyFeature>(ws.partDocument().nextObjectId());
        blocker->setName(QStringLiteral("LowerWrenchBlocker"));
        blocker->setImportedShape(BRepPrimAPI_MakeBox(gp_Pnt(66.0, 10.0, -35.0), 10.0, 60.0, 35.0).Shape());
        ws.partDocument().addFeature(std::move(blocker));
        ws.partDocument().recompute();

        const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws);
        assert(rep.geometryValid);
        assert(!rep.dfmAllClear);
        assert(rep.wrenchCollisionCount >= 1);
        assert(hasDiag(rep, QStringLiteral("DFM_WRENCH_COLLISION")));
    }

    // B: Long 450mm rail plate + tiny 3mm keepout spike in middle (lopsided > 120mm triangle defeats 60-step clamp)
    //    AND scan stored in meters (ScanTransform.scale = 1000.0) -> MUST catch DFM_STL_COLLISION!
    {
        Workspace::CadWorkspaceDocument ws;
        auto imp = std::make_unique<Model::ImportedBodyFeature>(ws.partDocument().nextObjectId());
        imp->setName(QStringLiteral("Long450mmRail"));
        imp->setImportedShape(BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, 0.0), 450.0, 40.0, 8.0).Shape());
        ws.partDocument().addFeature(std::move(imp));
        ws.partDocument().recompute();

        // Raw scan in meters (scale = 1000.0 -> world box X=[224, 227], Y=[18.5, 21.5], Z=[10.0, 30.0] -> 2.0 mm clearance!)
        auto meterMesh = makeClosedStlBox(0.224, 0.227, 0.0185, 0.0215, 0.010, 0.030);
        auto meterBvh = Scan::ScanBvh::build(meterMesh);
        ws.scanState().hasState = true;
        ws.scanState().transform.scale = 1000.0;
        ws.setRawScanResources(meterMesh, meterBvh);

        Workspace::VerifyOptions opts;
        opts.stlSampleStepMm = 6.0;
        opts.adaptiveStlThresholdMm = 12.0;
        opts.adaptiveStlFineStepMm = 2.0;
        opts.minRequiredStlClearanceMm = 5.0;
        const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws, opts);
        assert(rep.geometryValid);
        assert(!rep.dfmAllClear);
        assert(rep.minStlClearanceMm <= 2.6);
        assert(hasDiag(rep, QStringLiteral("DFM_STL_COLLISION")));
    }

    // C: Contract spatialAndKinematicClearance.minStaticClearanceToOemMm (5.0 mm) MUST be enforced automatically!
    {
        Workspace::CadWorkspaceDocument ws;
        auto imp = std::make_unique<Model::ImportedBodyFeature>(ws.partDocument().nextObjectId());
        imp->setName(QStringLiteral("PlateNearOem"));
        imp->setImportedShape(BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, 0.0), 80.0, 80.0, 8.0).Shape());
        ws.partDocument().addFeature(std::move(imp));
        ws.partDocument().recompute();

        auto oemMesh = makeClosedStlBox(10.0, 70.0, 10.0, 70.0, 11.0, 40.0); // 3.0 mm clearance < 5.0 mm contract!
        ws.setRawScanResources(oemMesh, Scan::ScanBvh::build(oemMesh));

        Workspace::VerifyOptions opts; // default minRequiredStlClearanceMm = -0.05
        opts.contractJson = QJsonObject{
            {QStringLiteral("tierA_HardGates"), QJsonObject{
                {QStringLiteral("spatialAndKinematicClearance"), QJsonObject{
                    {QStringLiteral("minStaticClearanceToOemMm"), 5.0},
                    {QStringLiteral("adaptiveStlSampleStepMm"), 2.0}
                }}
            }}
        };
        const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws, opts);
        assert(rep.geometryValid);
        assert(!rep.dfmAllClear);
        assert(hasDiag(rep, QStringLiteral("DFM_STL_COLLISION")));
    }
}

void runOptionalRealPg1Benchmark()
{
    const QString pg1Path = qEnvironmentVariable("TUBECAD_PG1_BENCHMARK_PATH");
    if (pg1Path.isEmpty() || !QFileInfo::exists(pg1Path)) return;

    std::cout << "[P0-3 Real STL Benchmark] Loading " << pg1Path.toStdString() << "...\n";
    std::string loadErr;
    auto mesh = Scan::ImmutableRawMesh::loadFromFile(pg1Path.toStdString(), &loadErr);
    assert(mesh && !mesh->empty());
    auto bvh = Scan::ScanBvh::build(mesh);
    assert(bvh && !bvh->empty());

    // Find an actual surface point on PG1_aligned.stl via closestPoint near origin
    Scan::ClosestPointHit hit;
    assert(bvh->closestPoint(Eigen::Vector3d(0.0, 0.0, 0.0), hit));
    const Eigen::Vector3d p = hit.position;
    Eigen::Vector3d n = hit.normal.norm() > 1e-6 ? hit.normal.normalized() : Eigen::Vector3d::UnitZ();

    Workspace::CadWorkspaceDocument ws;
    // Place a 120x80x10 mm plate whose center sits ~3 mm off the scan surface (within < 12 mm adaptive zone!)
    auto imp = std::make_unique<Model::ImportedBodyFeature>(ws.partDocument().nextObjectId());
    imp->setName(QStringLiteral("Pg1NearBracket"));
    imp->setImportedShape(BRepPrimAPI_MakeBox(gp_Pnt(p.x() - 60.0, p.y() - 40.0, p.z() + 2.0 * n.z()), 120.0, 80.0, 10.0).Shape());
    ws.partDocument().addFeature(std::move(imp));
    ws.partDocument().recompute();
    ws.setRawScanResources(mesh, bvh);

    Workspace::VerifyOptions opts;
    opts.stlSampleStepMm = 6.0;
    opts.adaptiveStlThresholdMm = 12.0;
    opts.adaptiveStlFineStepMm = 2.0;
    opts.minRequiredStlClearanceMm = 5.0;

    QElapsedTimer timer;
    timer.start();
    const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws, opts);
    const qint64 evalMs = timer.elapsed();
    std::cout << "  PG1_aligned.stl (" << mesh->triangleCount() << " tris) adaptive 2-pass eval: "
              << evalMs << " ms, minClr=" << rep.minStlClearanceMm
              << " mm, hits=" << rep.stlCollisionCount << ", dfmAllClear=" << rep.dfmAllClear << "\n";
    assert(rep.geometryValid);
    assert(!rep.dfmAllClear && hasDiag(rep, QStringLiteral("DFM_STL_COLLISION")));
    assert(evalMs < 15000);
}

} // namespace

int main()
{
    testPositive_AllThreeDfmGatesClear();
    testNegative1_ExtrudeCutBoltHoleWrenchCollisionAndFilletNoFalsePositive();
    testNegative2_AdaptiveStlClearanceThin4mmTab();
    testNegative3_ClassATig360StrictGateVsBackwardsCompatibleClassB();
    testAdversarial_CoaxialMixedHoles_LongFaceSubdivision_ScaledScan_AndContractClearance();
    runOptionalRealPg1Benchmark();
    std::cout << "[P0DfmHardeningTest] ALL POSITIVE & NEGATIVE CONTROLS PASSED!\n";
    return 0;
}
