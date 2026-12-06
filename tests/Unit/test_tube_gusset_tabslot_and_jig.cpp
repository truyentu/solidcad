// tests/Unit/test_tube_gusset_tabslot_and_jig.cpp
// Batch 11 Wave 11A Headless Quantitative TDD Gate:
// CornerGussetBuilder (+ FlatPlateDxfExporter), TabAndSlotBuilder, MirrorTubeOp, and WeldingJigStlBuilder.
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <TubeCAD/TubeCore/WeldingJigStlBuilder.h>

#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>
#include <TopAbs_State.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QTemporaryDir>

#include <Eigen/Core>

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

using namespace TubeCAD::TubeCore;
using TubeCAD::Geometry::Plane;
using TubeCAD::Model::FlatPlateDxfExporter;
using TubeCAD::Model::FlatPlateDxfReport;
using TubeCAD::Scan::ImmutableRawMesh;

namespace {

int addStraightTube(TubeFrameAssembly& a, const char* name, TubeRole role,
                    const Eigen::Vector3d& p0, const Eigen::Vector3d& p1, double od, double wall)
{
    CutWeldMemberSpec s;
    s.name = QString::fromLatin1(name);
    s.role = role;
    s.startPoint = p0;
    s.endPoint = p1;
    s.outerDiameterMm = od;
    s.wallThicknessMm = wall;
    return a.addCutWeldMember(s);
}

Eigen::Vector3d computeCentroid(const TopoDS_Shape& shape)
{
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const gp_Pnt c = props.CentreOfMass();
    return Eigen::Vector3d(c.X(), c.Y(), c.Z());
}

double shapeDistance(const TopoDS_Shape& a, const TopoDS_Shape& b)
{
    BRepExtrema_DistShapeShape ext(a, b);
    assert(ext.IsDone() && ext.NbSolution() > 0);
    return ext.Value();
}

int countDxfEntityKeyword(const QString& dxfText, const QString& entityName)
{
    const QStringList lines = dxfText.split(QLatin1Char('\n'));
    int count = 0;
    for (int i = 0; i + 1 < lines.size(); ++i) {
        if (lines[i].trimmed() == QStringLiteral("0") && lines[i + 1].trimmed() == entityName) {
            ++count;
        }
    }
    return count;
}

void testCornerGussetAndFlatPlateDxf()
{
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    const double anglesDeg[2] = {90.0, 60.0};
    for (double angleDeg : anglesDeg) {
        TubeFrameAssembly assembly;
        const double rad = angleDeg * (M_PI / 180.0);
        const int idA = addStraightTube(assembly, "TubeA_48_3", TubeRole::MainHoop,
                                        {0.0, 0.0, 0.0}, {400.0, 0.0, 0.0}, 48.3, 3.0);
        const int idB = addStraightTube(assembly, "TubeB_38_1", TubeRole::CrossBar,
                                        {0.0, 0.0, 0.0}, {400.0 * std::cos(rad), 400.0 * std::sin(rad), 0.0}, 38.1, 2.5);
        assert(idA > 0 && idB > 0);

        CornerGussetRequest req;
        req.legLengthMm = 80.0;
        req.thicknessMm = 4.0;
        req.weldGapMm = 1.0;
        req.lighteningHoleDiaMm = 20.0;

        const TubeFrameMember* mA = assembly.member(idA);
        const TubeFrameMember* mB = assembly.member(idB);
        const CornerGussetResult res = CornerGussetBuilder::buildCornerGusset(*mA, *mB, req);
        assert(res.success);
        assert(!res.gussetShape.IsNull());
        assert(BRepCheck_Analyzer(res.gussetShape).IsValid() == Standard_True);
        assert(std::abs(res.cornerAngleDeg - angleDeg) < 0.1);

        const double gapA = shapeDistance(res.gussetShape, mA->activeShape());
        const double gapB = shapeDistance(res.gussetShape, mB->activeShape());
        assert(gapA >= 0.95 && gapA <= 1.15);
        assert(gapB >= 0.95 && gapB <= 1.15);

        const QString dxfPath = tmpDir.filePath(QStringLiteral("gusset_%1deg.dxf").arg(static_cast<int>(angleDeg)));
        const FlatPlateDxfReport dxf = FlatPlateDxfExporter::exportShapeToDxf(res.gussetShape, dxfPath);
        assert(dxf.success);
        assert(std::abs(dxf.thicknessMm - 4.0) < 1e-3);
        assert(dxf.holeLoopCount == 1);
        assert(dxf.outerEntityCount == 3);
        assert(dxf.totalEntityCount == 4);

        QFile f(dxfPath);
        assert(f.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(f.readAll());
        assert(countDxfEntityKeyword(text, QStringLiteral("CIRCLE")) == 1);
        assert(countDxfEntityKeyword(text, QStringLiteral("LINE")) == 3);

        std::cout << "[PASS] CornerGusset (" << angleDeg << " deg): gapA=" << gapA
                  << " mm, gapB=" << gapB << " mm, DXF t=" << dxf.thicknessMm
                  << " mm, LINE=3, CIRCLE=1\n";
    }

    // FlipLegA check on continuous T-junction
    TubeFrameAssembly flipAsm;
    const int fh = addStraightTube(flipAsm, "ContHeader", TubeRole::MainHoop, {-300, 0, 0}, {300, 0, 0}, 48.3, 3.0);
    const int fb = addStraightTube(flipAsm, "TBranch", TubeRole::CrossBar, {0, 0, 0}, {0, 300, 0}, 38.1, 2.5);
    CornerGussetRequest flipReq; flipReq.flipLegA = false;
    const CornerGussetResult gPos = CornerGussetBuilder::buildCornerGusset(*flipAsm.member(fh), *flipAsm.member(fb), flipReq);
    flipReq.flipLegA = true;
    const CornerGussetResult gNeg = CornerGussetBuilder::buildCornerGusset(*flipAsm.member(fh), *flipAsm.member(fb), flipReq);
    assert(gPos.success && gNeg.success);
    assert(computeCentroid(gPos.gussetShape).x() * computeCentroid(gNeg.gussetShape).x() < -100.0);

    // Parallel tubes rejection check
    TubeFrameAssembly parAsm;
    const int p1 = addStraightTube(parAsm, "Par1", TubeRole::Custom, {0, 0, 0}, {300, 0, 0}, 38.1, 2.5);
    const int p2 = addStraightTube(parAsm, "Par2", TubeRole::Custom, {0, 20, 0}, {300, 20, 0}, 38.1, 2.5);
    const CornerGussetResult parRes = CornerGussetBuilder::buildCornerGusset(
        *parAsm.member(p1), *parAsm.member(p2), CornerGussetRequest{});
    assert(!parRes.success && parRes.errorCode == QStringLiteral("ERR_PARALLEL_TUBES"));
}

void testTabAndSlotBuilder()
{
    // Plate sitting at X in [-80, -0.5], Y in [-40, 40], Z in [-2, 2] (4 mm thick, 0.5 mm weld gap from receiver at X=0)
    BRepPrimAPI_MakeBox plateMaker(gp_Pnt(-80.0, -40.0, -2.0), 79.5, 80.0, 4.0);
    plateMaker.Build();
    assert(plateMaker.IsDone());
    const TopoDS_Shape plate = plateMaker.Shape();

    // Receiver wall at X in [0, 3.0], Y in [-60, 60], Z in [-30, 30] (3 mm thick)
    BRepPrimAPI_MakeBox recvMaker(gp_Pnt(0.0, -60.0, -30.0), 3.0, 120.0, 60.0);
    recvMaker.Build();
    assert(recvMaker.IsDone());
    const TopoDS_Shape receiver = recvMaker.Shape();

    const double volPlateBefore = TubeSolidBuilder::computeSolidVolumeMm3(plate);
    const double volRecvBefore = TubeSolidBuilder::computeSolidVolumeMm3(receiver);

    TabAndSlotRequest req;
    req.contactPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
    req.tabProtrudeDir = Eigen::Vector3d(1.0, 0.0, 0.0);
    req.tabWidthDir = Eigen::Vector3d(0.0, 1.0, 0.0);
    req.tabWidthMm = 20.0;
    req.tabDepthMm = 3.0;
    req.plateThicknessMm = 4.0;
    req.fitClearanceMm = 0.10;

    const TabAndSlotResult res = TabAndSlotBuilder::applyTabAndSlot(plate, receiver, req);
    assert(res.success);
    assert(BRepCheck_Analyzer(res.tabbedPlateShape).IsValid() == Standard_True);
    assert(BRepCheck_Analyzer(res.slottedReceiverShape).IsValid() == Standard_True);

    const double volPlateAfter = TubeSolidBuilder::computeSolidVolumeMm3(res.tabbedPlateShape);
    const double volRecvAfter = TubeSolidBuilder::computeSolidVolumeMm3(res.slottedReceiverShape);
    assert(volPlateAfter > volPlateBefore + 200.0);
    assert(volRecvAfter < volRecvBefore - 240.0);

    const double actualDist = shapeDistance(res.tabbedPlateShape, res.slottedReceiverShape);
    assert(std::abs(actualDist - 0.10) <= 0.05);
    assert(std::abs(res.measuredClearanceWidthMm - 0.10) <= 0.05);
    assert(std::abs(res.measuredClearanceThicknessMm - 0.10) <= 0.05);

    // Reject oversized fitClearanceMm > 0.5
    TabAndSlotRequest badReq = req;
    badReq.fitClearanceMm = 0.75;
    const TabAndSlotResult badRes = TabAndSlotBuilder::applyTabAndSlot(plate, receiver, badReq);
    assert(!badRes.success && badRes.errorCode == QStringLiteral("ERR_INVALID_TAB_PARAMS"));

    // Also verify Tab & Slot interlocking into a HOLLOW TUBE wall (Ø48.3 x 3.0 mm)
    TubeFrameAssembly tubeAsm;
    const int tubeId = addStraightTube(tubeAsm, "RecvTube", TubeRole::MainHoop,
                                       {-200.0, 0.0, 0.0}, {200.0, 0.0, 0.0}, 48.3, 3.0);
    const TopoDS_Shape recvTube = tubeAsm.member(tubeId)->activeShape();
    BRepPrimAPI_MakeBox gussetPlateMaker(gp_Pnt(-30.0, 24.65, -2.0), 60.0, 60.0, 4.0);
    gussetPlateMaker.Build();
    assert(gussetPlateMaker.IsDone());
    TabAndSlotRequest tubeSlotReq;
    tubeSlotReq.contactPoint = Eigen::Vector3d(0.0, 24.15, 0.0);
    tubeSlotReq.tabProtrudeDir = Eigen::Vector3d(0.0, -1.0, 0.0);
    tubeSlotReq.tabWidthDir = Eigen::Vector3d(1.0, 0.0, 0.0);
    tubeSlotReq.tabWidthMm = 20.0;
    tubeSlotReq.tabDepthMm = 3.0;
    tubeSlotReq.plateThicknessMm = 4.0;
    tubeSlotReq.fitClearanceMm = 0.10;
    const TabAndSlotResult tubeSlotRes = TabAndSlotBuilder::applyTabAndSlot(
        gussetPlateMaker.Shape(), recvTube, tubeSlotReq);
    assert(tubeSlotRes.success);
    assert(BRepCheck_Analyzer(tubeSlotRes.tabbedPlateShape).IsValid() == Standard_True);
    assert(BRepCheck_Analyzer(tubeSlotRes.slottedReceiverShape).IsValid() == Standard_True);
    const double tubeSlotDist = shapeDistance(tubeSlotRes.tabbedPlateShape, tubeSlotRes.slottedReceiverShape);
    assert(std::abs(tubeSlotDist - 0.10) <= 0.05);

    std::cout << "[PASS] TabAndSlot: volPlate +" << (volPlateAfter - volPlateBefore)
              << " mm3, volRecv " << (volRecvAfter - volRecvBefore)
              << " mm3, BRepExtrema=" << actualDist << " mm (W=" << res.measuredClearanceWidthMm
              << ", T=" << res.measuredClearanceThicknessMm << "), HollowTubeSlot=" << tubeSlotDist << " mm\n";
}

void testMirrorTubeOp()
{
    TubeFrameAssembly assembly;

    // 3-bend asymmetric BentTube
    BentTubeSpec bent;
    bent.name = QStringLiteral("LeftPillar3Bend");
    bent.role = TubeRole::APillarHalo;
    bent.dieId = QStringLiteral("DIE_48_145");
    bent.outerDiameterMm = 48.3;
    bent.wallThicknessMm = 3.0;
    bent.clrMm = 145.0;
    bent.minClampLengthMm = 75.0;
    bent.piPoints = {
        {-500.0, 0.0, 0.0},
        {-500.0, 0.0, 450.0},
        {-420.0, 350.0, 720.0},
        {-200.0, 700.0, 720.0},
        {-150.0, 950.0, 500.0}
    };
    const int bentId = assembly.addBentTube(bent);
    assert(bentId > 0);
    const TubeFrameMember* srcBent = assembly.member(bentId);
    assert(srcBent != nullptr && srcBent->bentValidation.ybcTable.size() == 3);

    const MirrorTubeResult mirBent = MirrorTubeOp::mirrorMember(
        *srcBent, Plane::YZ(), 101, QStringLiteral("RightPillar3Bend"));
    assert(mirBent.success);
    assert(mirBent.mirroredMember.kind == TubeMemberKind::BentTube);
    assert(mirBent.mirroredMember.bentSpec.dieId == bent.dieId);
    assert(mirBent.mirroredMember.bentSpec.clrMm == bent.clrMm);
    assert(mirBent.mirroredMember.bentValidation.ybcTable.size() == 3);
    assert(BRepCheck_Analyzer(mirBent.mirroredMember.rawShape).IsValid() == Standard_True);

    const double volSrcBent = TubeSolidBuilder::computeSolidVolumeMm3(srcBent->rawShape);
    const double volMirBent = TubeSolidBuilder::computeSolidVolumeMm3(mirBent.mirroredMember.rawShape);
    assert(std::abs(volMirBent - volSrcBent) / volSrcBent < 1e-6);

    const Eigen::Vector3d cSrc = computeCentroid(srcBent->rawShape);
    const Eigen::Vector3d cMir = computeCentroid(mirBent.mirroredMember.rawShape);
    assert(std::abs(cMir.x() + cSrc.x()) < 1e-3);
    assert(std::abs(cMir.y() - cSrc.y()) < 1e-3);
    assert(std::abs(cMir.z() - cSrc.z()) < 1e-3);

    // Straight CutWeldMember (DEC-SC-004: strictly ZERO YBC!)
    const int cwId = addStraightTube(assembly, "LeftDoorBar", TubeRole::DoorBar,
                                     {-400.0, 50.0, 150.0}, {-400.0, 500.0, 420.0}, 38.1, 2.5);
    const TubeFrameMember* srcCw = assembly.member(cwId);
    const MirrorTubeResult mirCw = MirrorTubeOp::mirrorMember(
        *srcCw, Plane::YZ(), 102, QStringLiteral("RightDoorBar"));
    assert(mirCw.success);
    assert(mirCw.mirroredMember.kind == TubeMemberKind::CutWeldMember);
    assert(mirCw.mirroredMember.bentValidation.ybcTable.empty());
    assert(BRepCheck_Analyzer(mirCw.mirroredMember.rawShape).IsValid() == Standard_True);

    const double volSrcCw = TubeSolidBuilder::computeSolidVolumeMm3(srcCw->rawShape);
    const double volMirCw = TubeSolidBuilder::computeSolidVolumeMm3(mirCw.mirroredMember.rawShape);
    assert(std::abs(volMirCw - volSrcCw) / volSrcCw < 1e-6);
    const Eigen::Vector3d cCwSrc = computeCentroid(srcCw->rawShape);
    const Eigen::Vector3d cCwMir = computeCentroid(mirCw.mirroredMember.rawShape);
    assert(std::abs(cCwMir.x() + cCwSrc.x()) < 1e-3);
    assert(std::abs(cCwMir.y() - cCwSrc.y()) < 1e-3);
    assert(std::abs(cCwMir.z() - cCwSrc.z()) < 1e-3);

    std::cout << "[PASS] MirrorTubeOp: 3-bend BentTube volRelErr="
              << std::abs(volMirBent - volSrcBent) / volSrcBent
              << ", CutWeld volRelErr=" << std::abs(volMirCw - volSrcCw) / volSrcCw
              << ", DEC-SC-004 empty YBC verified\n";
}

void testWeldingJigStlBuilder()
{
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    const double anglesDeg[2] = {90.0, 60.0};
    for (double angleDeg : anglesDeg) {
        TubeFrameAssembly assembly;
        const double rad = angleDeg * (M_PI / 180.0);
        const int idA = addStraightTube(assembly, "Header_48_3", TubeRole::MainHoop,
                                        {-200.0, 0.0, 0.0}, {200.0, 0.0, 0.0}, 48.3, 3.0);
        const int idB = addStraightTube(assembly, "Branch_38_1", TubeRole::CrossBar,
                                        {0.0, 0.0, 0.0}, {250.0 * std::cos(rad), 250.0 * std::sin(rad), 0.0}, 38.1, 2.5);

        const TubeFrameMember* mA = assembly.member(idA);
        const TubeFrameMember* mB = assembly.member(idB);

        WeldingJigRequest req;
        req.armLengthMm = 40.0;
        req.wallThicknessMm = 8.0;
        req.fdmClearanceMm = 0.30;
        req.openSlotAngleDeg = 110.0;
        req.meshDeflectionMm = 0.05;

        const WeldingJigResult jig = WeldingJigStlBuilder::buildJunctionJig(*mA, *mB, req);
        assert(jig.success);
        assert(!jig.jigShape.IsNull());
        assert(BRepCheck_Analyzer(jig.jigShape).IsValid() == Standard_True);
        assert(jig.triangleCount > 200);
        assert(jig.volumeMm3 > 1000.0);

        const double clearA = shapeDistance(jig.jigShape, mA->activeShape());
        const double clearB = shapeDistance(jig.jigShape, mB->activeShape());
        assert(clearA >= 0.28);
        assert(clearB >= 0.28);

        // Verify upward release slot (+Z) is open above junction while bottom cradle (-Z) is solid
        const double rA = mA->outerRadiusMm();
        const TopoDS_Shape topProbe = BRepBuilderAPI_MakeVertex(gp_Pnt(0.0, 0.0, 28.0)).Shape();
        assert(shapeDistance(jig.jigShape, topProbe) > 5.0);
        const gp_Pnt bottomCradlePt(0.0, 0.0, -(rA + req.fdmClearanceMm + 0.5 * req.wallThicknessMm));
        BRepClass3d_SolidClassifier botCls(jig.jigShape, bottomCradlePt, 1e-4);
        assert(botCls.State() == TopAbs_IN);
        assert(shapeDistance(jig.jigShape, BRepBuilderAPI_MakeVertex(bottomCradlePt).Shape()) < 1e-4);

        // F2: Verify actual printed sleeve wall thickness outside the FDM-cleared bore >= req.wallThicknessMm - 0.1 mm
        const double rBoreActual = shapeDistance(jig.jigShape, BRepBuilderAPI_MakeVertex(gp_Pnt(35.0, 0.0, 0.0)).Shape());
        const double dOutside = shapeDistance(jig.jigShape, BRepBuilderAPI_MakeVertex(gp_Pnt(35.0, 0.0, -60.0)).Shape());
        const double measuredWallMm = (60.0 - dOutside) - rBoreActual;
        assert(measuredWallMm >= req.wallThicknessMm - 0.1 && measuredWallMm <= req.wallThicknessMm + 0.1);

        const QString stlPath = tmpDir.filePath(QStringLiteral("jig_%1deg.stl").arg(static_cast<int>(angleDeg)));
        QString err;
        assert(WeldingJigStlBuilder::exportJigStl(jig.jigShape, stlPath, req.meshDeflectionMm, err));
        assert(QFileInfo::exists(stlPath));

        // F6: Explicitly verify overwriting an already-existing STL file on Windows
        assert(WeldingJigStlBuilder::exportJigStl(jig.jigShape, stlPath, req.meshDeflectionMm, err));
        const QFileInfo fi(stlPath);
        assert(fi.exists() && fi.size() > 84);
        QFile stlFile(stlPath);
        assert(stlFile.open(QIODevice::ReadOnly));
        const QByteArray rawStl = stlFile.readAll();
        stlFile.close();
        uint32_t hdrTriCount = 0;
        std::memcpy(&hdrTriCount, rawStl.constData() + 80, sizeof(uint32_t));
        assert(hdrTriCount > 200U);
        assert(rawStl.size() == 84 + 50 * static_cast<qsizetype>(hdrTriCount));

        std::string loadErr;
        const auto loaded = ImmutableRawMesh::loadFromFile(stlPath.toStdString(), &loadErr);
        assert(loaded && !loaded->empty());
        assert(loaded->triangleCount() == hdrTriCount);

        std::cout << "[PASS] WeldingJig (" << angleDeg << " deg): tris=" << jig.triangleCount
                  << ", loadedStlTris=" << loaded->triangleCount()
                  << ", clearA=" << clearA << " mm, clearB=" << clearB
                  << " mm, wall=" << measuredWallMm << " mm, overwriteBytes=" << fi.size() << "\n";
    }

    // F2 edge case: wallThicknessMm = 3.0, fdmClearanceMm = 4.0 (previously collapsed outer sleeve below bore radius!)
    {
        TubeFrameAssembly edgeAsm;
        const int idA = addStraightTube(edgeAsm, "EdgeHeader", TubeRole::MainHoop, {-200.0, 0.0, 0.0}, {200.0, 0.0, 0.0}, 48.3, 3.0);
        const int idB = addStraightTube(edgeAsm, "EdgeBranch", TubeRole::CrossBar, {0.0, 0.0, 0.0}, {0.0, 220.0, 0.0}, 38.1, 2.5);
        WeldingJigRequest edgeReq;
        edgeReq.armLengthMm = 40.0;
        edgeReq.wallThicknessMm = 3.0;
        edgeReq.fdmClearanceMm = 4.0;
        edgeReq.openSlotAngleDeg = 110.0;
        const WeldingJigResult edgeJig = WeldingJigStlBuilder::buildJunctionJig(*edgeAsm.member(idA), *edgeAsm.member(idB), edgeReq);
        assert(edgeJig.success && !edgeJig.jigShape.IsNull());
        assert(edgeJig.volumeMm3 > 0.0);
        assert(BRepCheck_Analyzer(edgeJig.jigShape).IsValid() == Standard_True);
        const double edgeBore = shapeDistance(edgeJig.jigShape, BRepBuilderAPI_MakeVertex(gp_Pnt(35.0, 0.0, 0.0)).Shape());
        const double edgeOut = shapeDistance(edgeJig.jigShape, BRepBuilderAPI_MakeVertex(gp_Pnt(35.0, 0.0, -60.0)).Shape());
        const double edgeWall = (60.0 - edgeOut) - edgeBore;
        assert(edgeWall >= 2.9 && edgeWall <= 3.1);
        std::cout << "[PASS] F2 WeldingJig Edge Case (wall=3.0, fdm=4.0): vol=" << edgeJig.volumeMm3
                  << " mm3, measuredWall=" << edgeWall << " mm\n";
    }
}

} // namespace

int main()
{
    testCornerGussetAndFlatPlateDxf();
    testTabAndSlotBuilder();
    testMirrorTubeOp();
    testWeldingJigStlBuilder();

    std::cout << "ALL TubeGussetTabSlotAndJigTest checks PASSED!\n";
    return 0;
}
