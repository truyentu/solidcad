// tests/Unit/test_w2_gate_g3_rollcage.cpp
// Batch 11 Wave 11A — Gate G3 / Workflow W2 Exit Proof:
// Full Roll Cage + Mirrored A-Pillar + Auto-Notch (Laser ID) + Corner Gusset + Tab & Slot Footplate
// + StlCollisionClearanceMap (non-identity ScanTransform, Clear vs Penetrating)
// + TigTorchClearanceChecker (24/24 open vs STL firewall vs solid obstacle) + Jig STL & Gusset DXF.
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanTransform.h>
#include <TubeCAD/TubeCore/AutoNotchSolver.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>
#include <TubeCAD/TubeCore/TubeDfmClearance.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <TubeCAD/TubeCore/WeldingJigStlBuilder.h>

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <gp_Pnt.hxx>

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <Eigen/Geometry>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

using namespace TubeCAD::TubeCore;
using TubeCAD::Geometry::Plane;
using TubeCAD::Model::FlatPlateDxfExporter;
using TubeCAD::Model::FlatPlateDxfReport;
using TubeCAD::Scan::ImmutableRawMesh;
using TubeCAD::Scan::ScanBvh;
using TubeCAD::Scan::ScanTransform;

namespace {

void appendWorldQuad(std::vector<float>& rawVerts, std::vector<float>& rawNormals,
                     const ScanTransform& xform,
                     const Eigen::Vector3d& w0, const Eigen::Vector3d& w1,
                     const Eigen::Vector3d& w2, const Eigen::Vector3d& w3,
                     int nx = 8, int ny = 8)
{
    auto emitTri = [&](const Eigen::Vector3d& aW, const Eigen::Vector3d& bW, const Eigen::Vector3d& cW) {
        const Eigen::Vector3d a = xform.worldToRaw(aW);
        const Eigen::Vector3d b = xform.worldToRaw(bW);
        const Eigen::Vector3d c = xform.worldToRaw(cW);
        const Eigen::Vector3d n = (b - a).cross(c - a).normalized();
        rawVerts.insert(rawVerts.end(), {
            static_cast<float>(a.x()), static_cast<float>(a.y()), static_cast<float>(a.z()),
            static_cast<float>(b.x()), static_cast<float>(b.y()), static_cast<float>(b.z()),
            static_cast<float>(c.x()), static_cast<float>(c.y()), static_cast<float>(c.z())
        });
        rawNormals.insert(rawNormals.end(), {
            static_cast<float>(n.x()), static_cast<float>(n.y()), static_cast<float>(n.z())
        });
    };

    auto bilinear = [&](double u, double v) {
        return (1.0 - u) * (1.0 - v) * w0 + u * (1.0 - v) * w1 + u * v * w2 + (1.0 - u) * v * w3;
    };

    for (int iy = 0; iy < ny; ++iy) {
        const double v0 = static_cast<double>(iy) / ny;
        const double v1 = static_cast<double>(iy + 1) / ny;
        for (int ix = 0; ix < nx; ++ix) {
            const double u0 = static_cast<double>(ix) / nx;
            const double u1 = static_cast<double>(ix + 1) / nx;
            const Eigen::Vector3d p00 = bilinear(u0, v0);
            const Eigen::Vector3d p10 = bilinear(u1, v0);
            const Eigen::Vector3d p11 = bilinear(u1, v1);
            const Eigen::Vector3d p01 = bilinear(u0, v1);
            emitTri(p00, p10, p11);
            emitTri(p00, p11, p01);
        }
    }
}

ScanTransform makeNonIdentityScanTransform()
{
    ScanTransform t;
    t.scale = 2.0; // Non-unit scale (raw coordinates are half of mm world coordinates)
    t.alignmentMatrix = Eigen::Matrix4d::Identity();
    const double yaw = 35.0 * (M_PI / 180.0);
    t.alignmentMatrix.block<3, 3>(0, 0) = Eigen::AngleAxisd(yaw, Eigen::Vector3d::UnitZ()).toRotationMatrix();
    t.alignmentMatrix.block<3, 1>(0, 3) = Eigen::Vector3d(120.0, -45.0, 25.0);
    assert(t.isValid() && !t.isIdentity());
    return t;
}

StlClearanceContext buildVehicleShellContext(const ScanTransform& xform,
                                             double roofWorldZ,
                                             bool addTightFirewallBehindSeam)
{
    std::vector<float> verts, normals;
    // Vehicle roof shell panel above roll cage: X in [-600, 600], Y in [-250, 750]
    appendWorldQuad(verts, normals, xform,
                    {-600.0, -250.0, roofWorldZ}, {600.0, -250.0, roofWorldZ},
                    {600.0, 750.0, roofWorldZ}, {-600.0, 750.0, roofWorldZ}, 12, 10);

    if (addTightFirewallBehindSeam) {
        // Tight vertical firewall 10 mm behind CrossBar's -Y outer wall (CrossBar OD=38 -> Y=-19 => firewall Y=-29)
        const double fwY = -29.0;
        appendWorldQuad(verts, normals, xform,
                        {-550.0, fwY, 150.0}, {550.0, fwY, 150.0},
                        {550.0, fwY, 650.0}, {-550.0, fwY, 650.0}, 10, 8);
    }

    StlClearanceContext ctx;
    ctx.rawMesh = ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    ctx.bvh = ScanBvh::build(ctx.rawMesh);
    ctx.transform = xform;
    assert(ctx.isValid());
    return ctx;
}

} // namespace

int main()
{
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    // 1. Build Roll Cage Assembly (MainHoop + APillarLeft + Mirrored APillarRight + CrossBar + DoorBar)
    TubeFrameAssembly assembly;

    BentTubeSpec hoop;
    hoop.name = QStringLiteral("MainHoop");
    hoop.role = TubeRole::MainHoop;
    hoop.dieId = QStringLiteral("DIE_48_145");
    hoop.outerDiameterMm = 48.3;
    hoop.wallThicknessMm = 3.0;
    hoop.clrMm = 145.0;
    hoop.minClampLengthMm = 75.0;
    hoop.piPoints = {{-400.0, 0.0, 0.0}, {-400.0, 0.0, 750.0}, {400.0, 0.0, 750.0}, {400.0, 0.0, 0.0}};
    const int hoopId = assembly.addBentTube(hoop);
    assert(hoopId > 0);

    BentTubeSpec aPillarL;
    aPillarL.name = QStringLiteral("APillar_L");
    aPillarL.role = TubeRole::APillarHalo;
    aPillarL.dieId = QStringLiteral("DIE_44_120");
    aPillarL.outerDiameterMm = 44.5;
    aPillarL.wallThicknessMm = 2.6;
    aPillarL.clrMm = 120.0;
    aPillarL.minClampLengthMm = 70.0;
    aPillarL.piPoints = {{-400.0, -5.0, 560.0}, {-400.0, 420.0, 560.0}, {-400.0, 620.0, 0.0}};
    const int aPillarLId = assembly.addBentTube(aPillarL);
    assert(aPillarLId > 0);

    const MirrorTubeResult aPillarRMir = MirrorTubeOp::mirrorMember(
        *assembly.member(aPillarLId), Plane::YZ(), 99, QStringLiteral("APillar_R"));
    assert(aPillarRMir.success);
    const int aPillarRId = assembly.addBentTube(aPillarRMir.mirroredMember.bentSpec);
    assert(aPillarRId > 0);

    CutWeldMemberSpec cross;
    cross.name = QStringLiteral("CrossBar");
    cross.role = TubeRole::CrossBar;
    cross.startPoint = {-410.0, 0.0, 350.0};
    cross.endPoint = {410.0, 0.0, 350.0};
    cross.outerDiameterMm = 38.0;
    cross.wallThicknessMm = 2.5;
    const int crossId = assembly.addCutWeldMember(cross);
    assert(crossId > 0);

    CutWeldMemberSpec door;
    door.name = QStringLiteral("DoorBar_L");
    door.role = TubeRole::DoorBar;
    door.startPoint = {-400.0, 520.0, 180.0};
    door.endPoint = {-400.0, -5.0, 470.0};
    door.outerDiameterMm = 38.0;
    door.wallThicknessMm = 2.5;
    const int doorId = assembly.addCutWeldMember(door);
    assert(doorId > 0);

    // 2. Run AutoNotchSolver (4-Axis Laser ID, weldGap = 0.5 mm)
    AutoNotchOptions notchOpts;
    notchOpts.wallMode = LaserWallMode::InnerDiameter;
    notchOpts.weldGapMm = 0.5;
    const AutoNotchReport notchReport = AutoNotchSolver::solve(assembly, notchOpts);
    assert(notchReport.failed == 0);
    assert(notchReport.succeeded >= 5);
    for (const TubeFrameMember& m : assembly.members()) {
        assert(!m.activeShape().IsNull());
        assert(BRepCheck_Analyzer(m.activeShape()).IsValid() == Standard_True);
    }
    std::cout << "[PASS] W2 AutoNotchSolver: succeeded=" << notchReport.succeeded
              << ", failed=" << notchReport.failed << "\n";

    // 3. Build Corner Gusset + Tab & Slot Footplate Bracket
    const TubeFrameMember* hoopMember = assembly.member(hoopId);
    const TubeFrameMember* crossMember = assembly.member(crossId);
    assert(hoopMember != nullptr && crossMember != nullptr);

    CornerGussetRequest gusReq;
    gusReq.legLengthMm = 80.0;
    gusReq.thicknessMm = 4.0;
    gusReq.weldGapMm = 1.0;
    gusReq.lighteningHoleDiaMm = 20.0;
    const CornerGussetResult gusRes = CornerGussetBuilder::buildCornerGusset(*hoopMember, *crossMember, gusReq);
    assert(gusRes.success && BRepCheck_Analyzer(gusRes.gussetShape).IsValid() == Standard_True);

    BRepPrimAPI_MakeBox footplateBox(gp_Pnt(-460.0, -60.0, -4.0), 120.0, 120.0, 4.0);
    footplateBox.Build();
    assert(footplateBox.IsDone());
    BRepPrimAPI_MakeBox uprightBracketBox(gp_Pnt(-460.0, -2.0, 0.5), 60.0, 4.0, 50.0);
    uprightBracketBox.Build();
    assert(uprightBracketBox.IsDone());

    TabAndSlotRequest tsReq;
    tsReq.contactPoint = Eigen::Vector3d(-430.0, 0.0, 0.0);
    tsReq.tabProtrudeDir = Eigen::Vector3d(0.0, 0.0, -1.0);
    tsReq.tabWidthDir = Eigen::Vector3d(1.0, 0.0, 0.0);
    tsReq.tabWidthMm = 20.0;
    tsReq.tabDepthMm = 4.0;
    tsReq.plateThicknessMm = 4.0;
    tsReq.fitClearanceMm = 0.10;
    const TabAndSlotResult tsRes = TabAndSlotBuilder::applyTabAndSlot(
        uprightBracketBox.Shape(), footplateBox.Shape(), tsReq);
    assert(tsRes.success);
    assert(BRepCheck_Analyzer(tsRes.tabbedPlateShape).IsValid() == Standard_True);
    assert(BRepCheck_Analyzer(tsRes.slottedReceiverShape).IsValid() == Standard_True);

    std::vector<TopoDS_Shape> cageAndBracketShapes;
    for (const TubeFrameMember& m : assembly.members()) cageAndBracketShapes.push_back(m.activeShape());
    cageAndBracketShapes.push_back(gusRes.gussetShape);
    cageAndBracketShapes.push_back(tsRes.tabbedPlateShape);
    cageAndBracketShapes.push_back(tsRes.slottedReceiverShape);

    // 4. StlCollisionClearanceMap (non-identity ScanTransform): Clear roof (+20 mm) vs Penetrating roof (-5 mm)
    const ScanTransform scanXform = makeNonIdentityScanTransform();
    const double hoopTopZ = 750.0 + 0.5 * 48.3; // 774.15 mm

    const StlClearanceContext clearRoofCtx = buildVehicleShellContext(scanXform, hoopTopZ + 20.0, false);
    const ClearanceMapReport clearReport = StlCollisionClearanceMap::evaluate(cageAndBracketShapes, clearRoofCtx, 4.0, 5.0);
    assert(clearReport.valid);
    assert(clearReport.collisionCount == 0);
    assert(clearReport.minClearanceMm > 10.0);
    std::cout << "[PASS] W2 STL Clearance (Clear Roof +20 mm): min=" << clearReport.minClearanceMm
              << " mm, collisions=" << clearReport.collisionCount << ", samples=" << clearReport.samples.size() << "\n";

    const StlClearanceContext hitRoofCtx = buildVehicleShellContext(scanXform, hoopTopZ - 5.0, false);
    const ClearanceMapReport hitReport = StlCollisionClearanceMap::evaluate(cageAndBracketShapes, hitRoofCtx, 4.0, 5.0);
    assert(hitReport.valid);
    assert(hitReport.collisionCount > 0);
    assert(hitReport.minClearanceMm < 0.0);
    std::cout << "[PASS] W2 STL Clearance (Penetrating Roof -5 mm): min=" << hitReport.minClearanceMm
              << " mm, collisions=" << hitReport.collisionCount << "\n";

    // 5. TigTorchClearanceChecker (24 points every 15 deg around CrossBar -> MainHoop notch seam)
    const TigTorchSpec tigSpec;
    assert(tigSpec.seamSampleCount == 24);

    // 5A: Open space -> 24/24 accessible
    const TigClearanceReport tigOpen = TigTorchClearanceChecker::checkJunction(
        *crossMember, *hoopMember, &clearRoofCtx, {}, tigSpec);
    assert(tigOpen.valid && tigOpen.totalPoints == 24);
    assert(tigOpen.accessibleCount == 24 && tigOpen.blockedCount == 0 && tigOpen.allAccessible);
    std::cout << "[PASS] W2 TIG Clearance (Open Space): " << tigOpen.accessibleCount
              << "/" << tigOpen.totalPoints << " accessible\n";

    // 5B: Tight STL firewall 10 mm behind -Y side of seam -> blockedCount > 0
    const StlClearanceContext fwCtx = buildVehicleShellContext(scanXform, hoopTopZ + 20.0, true);
    const TigClearanceReport tigFirewall = TigTorchClearanceChecker::checkJunction(
        *crossMember, *hoopMember, &fwCtx, {}, tigSpec);
    assert(tigFirewall.valid && tigFirewall.totalPoints == 24);
    assert(tigFirewall.blockedCount > 0 && !tigFirewall.allAccessible);
    std::cout << "[PASS] W2 TIG Clearance (STL Firewall 10 mm): blocked=" << tigFirewall.blockedCount
              << "/" << tigFirewall.totalPoints << "\n";

    // 5C: Adjacent solid obstacle bracket blocking upper half of seam -> blockedCount > 0
    BRepPrimAPI_MakeBox obstacleBox(gp_Pnt(-415.0, -45.0, 382.0), 170.0, 90.0, 12.0);
    obstacleBox.Build();
    assert(obstacleBox.IsDone());
    const TigClearanceReport tigObstacle = TigTorchClearanceChecker::checkJunction(
        *crossMember, *hoopMember, &clearRoofCtx, {obstacleBox.Shape()}, tigSpec);
    assert(tigObstacle.valid && tigObstacle.totalPoints == 24);
    assert(tigObstacle.blockedCount > 0 && !tigObstacle.allAccessible);
    std::cout << "[PASS] W2 TIG Clearance (Solid Obstacle Bracket): blocked=" << tigObstacle.blockedCount
              << "/" << tigObstacle.totalPoints << "\n";

    // 6. Export Welding Jig STL + Corner Gusset 1:1 DXF
    const WeldingJigResult jigRes = WeldingJigStlBuilder::buildJunctionJig(*hoopMember, *crossMember);
    assert(jigRes.success && BRepCheck_Analyzer(jigRes.jigShape).IsValid() == Standard_True);
    const QString jigStlPath = tmpDir.filePath(QStringLiteral("rollcage_corner_jig.stl"));
    QString stlErr;
    assert(WeldingJigStlBuilder::exportJigStl(jigRes.jigShape, jigStlPath, 0.05, stlErr));
    std::string stlLoadErr;
    const auto loadedJig = ImmutableRawMesh::loadFromFile(jigStlPath.toStdString(), &stlLoadErr);
    assert(loadedJig && loadedJig->triangleCount() > 200);

    const QString gusDxfPath = tmpDir.filePath(QStringLiteral("rollcage_corner_gusset.dxf"));
    const FlatPlateDxfReport gusDxf = FlatPlateDxfExporter::exportShapeToDxf(gusRes.gussetShape, gusDxfPath);
    assert(gusDxf.success && std::abs(gusDxf.thicknessMm - 4.0) < 1e-3 && gusDxf.holeLoopCount == 1);
    QFile dxfFile(gusDxfPath);
    assert(dxfFile.open(QIODevice::ReadOnly));
    const QString dxfText = QString::fromUtf8(dxfFile.readAll());
    assert(dxfText.contains(QStringLiteral("ENTITIES")) &&
           dxfText.contains(QStringLiteral("CIRCLE")) &&
           dxfText.contains(QStringLiteral("EOF")));

    std::cout << "[PASS] W2 Exports: Jig STL (" << loadedJig->triangleCount()
              << " tris) & Gusset DXF (t=" << gusDxf.thicknessMm << " mm, entities="
              << gusDxf.totalEntityCount << ")\n";

    // 7. F1/F4/F6 Regression: 500 mm piercing tube, 3" hollow tube roof hit, clear U-bracket, mismatched BVH guard
    {
        auto makeFlatStlCtx = [&](double zWorld, double xMin, double xMax, double yMin, double yMax) {
            std::vector<float> v, n;
            appendWorldQuad(v, n, scanXform, {xMin, yMin, zWorld}, {xMax, yMin, zWorld},
                            {xMax, yMax, zWorld}, {xMin, yMax, zWorld}, 10, 10);
            StlClearanceContext ctx;
            ctx.rawMesh = ImmutableRawMesh::fromTriangleSoup(std::move(v), std::move(n));
            ctx.bvh = ScanBvh::build(ctx.rawMesh);
            ctx.transform = scanXform;
            assert(ctx.isValid());
            return ctx;
        };

        // 7a. Long 500 mm vertical tube piercing flat STL floor by 10 mm -> minClearance ≈ -10.0 mm
        TubeFrameAssembly longAsm;
        CutWeldMemberSpec longSpec;
        longSpec.name = QStringLiteral("Vert500");
        longSpec.startPoint = {0.0, 0.0, -10.0};
        longSpec.endPoint = {0.0, 0.0, 490.0};
        longSpec.outerDiameterMm = 48.3;
        longSpec.wallThicknessMm = 3.0;
        const int longId = longAsm.addCutWeldMember(longSpec);
        const StlClearanceContext floorCtx = makeFlatStlCtx(0.0, -250.0, 250.0, -250.0, 250.0);
        const ClearanceMapReport longRep = StlCollisionClearanceMap::evaluate(
            {longAsm.member(longId)->activeShape()}, floorCtx, 4.0, 5.0);
        assert(longRep.valid);
        assert(longRep.collisionCount > 0);
        assert(std::abs(longRep.minClearanceMm - (-10.0)) < 0.75);
        std::cout << "[PASS] F1 Long 500mm Tube Piercing Floor (-10 mm): min=" << longRep.minClearanceMm
                  << " mm, collisions=" << longRep.collisionCount << "\n";

        // 7b. Large 3" hollow tube (OD 76.2, wall 3.0, ID 70.2) penetrating flat STL roof by 5 mm -> minClearance ≈ -5.0 mm
        TubeFrameAssembly largeAsm;
        CutWeldMemberSpec largeSpec;
        largeSpec.name = QStringLiteral("Tube3Inch");
        largeSpec.startPoint = {-250.0, 0.0, 0.0};
        largeSpec.endPoint = {250.0, 0.0, 0.0};
        largeSpec.outerDiameterMm = 76.2;
        largeSpec.wallThicknessMm = 3.0;
        const int largeId = largeAsm.addCutWeldMember(largeSpec);
        const StlClearanceContext roof3Ctx = makeFlatStlCtx(38.1 - 5.0, -400.0, 400.0, -250.0, 250.0);
        const ClearanceMapReport largeRep = StlCollisionClearanceMap::evaluate(
            {largeAsm.member(largeId)->activeShape()}, roof3Ctx, 4.0, 5.0);
        assert(largeRep.valid);
        assert(largeRep.collisionCount > 0);
        assert(std::abs(largeRep.minClearanceMm - (-5.0)) < 0.75);
        std::cout << "[PASS] F1 3-Inch Hollow Tube Penetrating Roof (-5 mm): min=" << largeRep.minClearanceMm
                  << " mm, collisions=" << largeRep.collisionCount << "\n";

        // 7c. U-bracket / clevis (2 parallel ears 40 mm apart) with STL sheet 20 mm clear in gap -> ZERO false positives
        BRepPrimAPI_MakeBox uBase(gp_Pnt(-60.0, -30.0, -25.0), 10.0, 60.0, 50.0);
        BRepPrimAPI_MakeBox uTop(gp_Pnt(-50.0, -30.0, 20.0), 100.0, 60.0, 5.0);
        BRepPrimAPI_MakeBox uBot(gp_Pnt(-50.0, -30.0, -25.0), 100.0, 60.0, 5.0);
        uBase.Build(); uTop.Build(); uBot.Build();
        BRepAlgoAPI_Fuse f1(uBase.Shape(), uTop.Shape()); f1.Build(); assert(f1.IsDone());
        BRepAlgoAPI_Fuse f2(f1.Shape(), uBot.Shape()); f2.Build(); assert(f2.IsDone());
        const StlClearanceContext gapCtx = makeFlatStlCtx(0.0, -25.0, 75.0, -60.0, 60.0);
        const ClearanceMapReport uRep = StlCollisionClearanceMap::evaluate({f2.Shape()}, gapCtx, 4.0, 5.0);
        assert(uRep.valid);
        assert(uRep.collisionCount == 0);
        assert(uRep.minClearanceMm > 15.0 && uRep.minClearanceMm < 21.0);
        std::cout << "[PASS] F1/F4 U-Bracket Clear Gap (+20 mm): min=+" << uRep.minClearanceMm
                  << " mm, collisions=" << uRep.collisionCount << "\n";

        // 7d. F6: StlClearanceContext rejects mismatched rawMesh vs bvh->mesh()
        StlClearanceContext mismatchCtx = floorCtx;
        mismatchCtx.bvh = roof3Ctx.bvh;
        assert(!mismatchCtx.isValid());
        const ClearanceMapReport mismatchRep = StlCollisionClearanceMap::evaluate({f2.Shape()}, mismatchCtx, 4.0, 5.0);
        assert(!mismatchRep.valid && mismatchRep.errorCode == QStringLiteral("ERR_NO_STL_SCAN"));
    }

    std::cout << "ALL W2GateG3RollCageTest checks PASSED!\n";
    return 0;
}
