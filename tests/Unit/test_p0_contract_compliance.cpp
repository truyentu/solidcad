// tests/Unit/test_p0_contract_compliance.cpp
// Phase P0-2 Headless Geometric TDD (1 Positive Control + 6 Negative Controls) against VehicleContract_EMoto_v1.json.

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/TubeCore/AutoNotchSolver.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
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

#include <Eigen/Geometry>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace TubeCAD;

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

TopoDS_Shape makeBox(double x0, double y0, double z0, double dx, double dy, double dz)
{
    BRepPrimAPI_MakeBox mb(gp_Pnt(x0, y0, z0), dx, dy, dz);
    mb.Build();
    assert(mb.IsDone());
    return mb.Shape();
}

TopoDS_Shape cutCylinderThrough(const TopoDS_Shape& base,
                                const Eigen::Vector3d& center,
                                const Eigen::Vector3d& axisDir,
                                double radiusMm,
                                double lengthMm)
{
    const Eigen::Vector3d u = axisDir.normalized();
    const Eigen::Vector3d start = center - 0.5 * lengthMm * u;
    BRepPrimAPI_MakeCylinder mc(
        gp_Ax2(gp_Pnt(start.x(), start.y(), start.z()), gp_Dir(u.x(), u.y(), u.z())),
        radiusMm, lengthMm);
    mc.Build();
    assert(mc.IsDone());
    BRepAlgoAPI_Cut cut(base, mc.Shape());
    cut.Build();
    assert(cut.IsDone() && !cut.Shape().IsNull());
    assert(BRepCheck_Analyzer(cut.Shape()).IsValid() == Standard_True);
    return cut.Shape();
}

// Dual-ear clevis bracket centered at origin with left ear at +earHalfSpanY and right ear at -earHalfSpanY.
TopoDS_Shape makeClevisBracket(const Eigen::Vector3d& origin,
                               const Eigen::Vector3d& boreAxis,
                               double boreDiaMm,
                               double earHalfSpanY,
                               double earThickY,
                               double earSizeXZ,
                               double rightEarZOffsetMm = 0.0)
{
    const double halfS = 0.5 * earSizeXZ;
    const TopoDS_Shape leftEar = makeBox(
        origin.x() - halfS, origin.y() + earHalfSpanY - 0.5 * earThickY, origin.z() - halfS,
        earSizeXZ, earThickY, earSizeXZ);
    const TopoDS_Shape rightEar = makeBox(
        origin.x() - halfS, origin.y() - earHalfSpanY - 0.5 * earThickY, origin.z() - halfS + rightEarZOffsetMm,
        earSizeXZ, earThickY, earSizeXZ);
    // Connecting web bridge along bottom of the two ears so the clevis is one valid solid body
    const TopoDS_Shape bridge = makeBox(
        origin.x() - halfS, origin.y() - earHalfSpanY - 0.5 * earThickY, origin.z() - halfS - 8.0,
        earSizeXZ, 2.0 * earHalfSpanY + earThickY, 10.0);

    BRepAlgoAPI_Fuse f1(leftEar, bridge);
    f1.Build();
    assert(f1.IsDone());
    BRepAlgoAPI_Fuse f2(f1.Shape(), rightEar);
    f2.Build();
    assert(f2.IsDone());

    const Eigen::Vector3d leftCenter(origin.x(), origin.y() + earHalfSpanY, origin.z());
    const Eigen::Vector3d rightCenter(origin.x(), origin.y() - earHalfSpanY, origin.z() + rightEarZOffsetMm);
    TopoDS_Shape res = cutCylinderThrough(f2.Shape(), leftCenter, boreAxis, 0.5 * boreDiaMm, earThickY + 12.0);
    res = cutCylinderThrough(res, rightCenter, boreAxis, 0.5 * boreDiaMm, earThickY + 12.0);
    return res;
}

void addSolidComponent(Workspace::CadWorkspaceDocument& ws, const QString& name, const TopoDS_Shape& shape)
{
    auto feat = std::make_unique<Model::ImportedBodyFeature>(ws.partDocument().nextObjectId());
    feat->setName(name);
    feat->setImportedShape(shape);
    ws.partDocument().addFeature(std::move(feat));
    ws.partDocument().recompute();
}

struct MiniScooterConfig {
    Eigen::Vector3d headtubeShiftMm = Eigen::Vector3d::Zero();
    double swingarmAxisTiltDeg = 0.0;
    double swingarmRightEarZOffsetMm = 0.0;
    bool monolithicCollapse = false;
    double extraLengthMm = 0.0;
};

void buildMiniEmotoScooterFrame(Workspace::CadWorkspaceDocument& ws, const MiniScooterConfig& cfg = {})
{
    if (cfg.monolithicCollapse) {
        addSolidComponent(ws, QStringLiteral("MonolithicBlock"), makeBox(150.0, -150.0, 260.0, 1050.0, 300.0, 520.0));
        return;
    }

    // 1) Headtube: OD=56.0, WT=4.0 -> ID=48.0 mm exact bearing bore!
    const Eigen::Vector3d htOrigin = Eigen::Vector3d(1175.0, 0.0, 740.0) + cfg.headtubeShiftMm;
    const Eigen::Vector3d htAxis = Eigen::Vector3d(-0.422618, 0.0, 0.906308).normalized();
    {
        TubeCore::CutWeldMemberSpec ht;
        ht.name = QStringLiteral("Headtube");
        ht.role = TubeCore::TubeRole::MainHoop;
        ht.startPoint = htOrigin - 80.0 * htAxis;
        ht.endPoint = htOrigin + 80.0 * htAxis;
        ht.outerDiameterMm = 56.0;
        ht.wallThicknessMm = 4.0;
        assert(ws.tubeAssembly().addCutWeldMember(ht) > 0);
    }

    // 2 & 3) Twin underfloor step-through downtubes (Left & Right, Y = +/- 120 mm, step-through floor at Z = 285 mm)
    for (int side : {1, -1}) {
        TubeCore::BentTubeSpec dt;
        dt.name = (side > 0) ? QStringLiteral("DowntubeLeft") : QStringLiteral("DowntubeRight");
        dt.role = TubeCore::TubeRole::APillarHalo;
        dt.outerDiameterMm = 32.0;
        dt.wallThicknessMm = 2.5;
        dt.clrMm = 95.0;
        dt.minClampLengthMm = 60.0;
        dt.piPoints = {
            Eigen::Vector3d(1130.0, side * 120.0, 620.0),
            Eigen::Vector3d(1010.0, side * 120.0, 285.0),
            Eigen::Vector3d(490.0,  side * 120.0, 285.0)
        };
        assert(ws.tubeAssembly().addBentTube(dt) > 0);
    }

    // 4) FloorCrossBrace connecting twin underfloor rails
    {
        TubeCore::CutWeldMemberSpec cb;
        cb.name = QStringLiteral("FloorCrossBrace");
        cb.role = TubeCore::TubeRole::CrossBar;
        cb.startPoint = Eigen::Vector3d(840.0, -120.0, 285.0);
        cb.endPoint = Eigen::Vector3d(840.0, 120.0, 285.0);
        cb.outerDiameterMm = 25.0;
        cb.wallThicknessMm = 2.0;
        assert(ws.tubeAssembly().addCutWeldMember(cb) > 0);
    }

    // 5 & 6) RearSubframe Left & Right (routed cleanly behind/above swingarm pivot so M14 wrench has full clearance)
    for (int side : {1, -1}) {
        TubeCore::CutWeldMemberSpec rs;
        rs.name = (side > 0) ? QStringLiteral("RearSubframeLeft") : QStringLiteral("RearSubframeRight");
        rs.role = TubeCore::TubeRole::DoorBar;
        rs.startPoint = Eigen::Vector3d(490.0, side * 120.0, 365.0);
        rs.endPoint = Eigen::Vector3d(150.0 - cfg.extraLengthMm, side * 110.0, 650.0);
        rs.outerDiameterMm = 25.0;
        rs.wallThicknessMm = 2.0;
        assert(ws.tubeAssembly().addCutWeldMember(rs) > 0);
    }

    // Auto-notch intersecting tubes cleanly
    TubeCore::AutoNotchSolver::solve(ws.tubeAssembly());

    // 7) Solid Component #1: BatteryTray (top face at Z = 295.0 mm, centered at [720, 0, 295], normal +Z)
    addSolidComponent(ws, QStringLiteral("BatteryTray"), makeBox(630.0, -75.0, 289.0, 180.0, 150.0, 6.0));

    // 8) Solid Component #2: SwingarmPivotBracket (dual-ear Ø14.0 mm bore at [470, 0, 315], axis [0,1,0])
    const double tiltRad = cfg.swingarmAxisTiltDeg * kDegToRad;
    const Eigen::Vector3d swingAxis(std::sin(tiltRad), std::cos(tiltRad), 0.0);
    addSolidComponent(
        ws, QStringLiteral("SwingarmPivotBracket"),
        makeClevisBracket(Eigen::Vector3d(470.0, 0.0, 315.0), swingAxis, 14.0, 80.0, 12.0, 36.0, cfg.swingarmRightEarZOffsetMm));

    // 9) Solid Component #3: MotorMountBracket (dual-ear Ø10.0 mm bore at [595, 0, 315], axis [0,1,0])
    addSolidComponent(
        ws, QStringLiteral("MotorMountBracket"),
        makeClevisBracket(Eigen::Vector3d(595.0, 0.0, 315.0), Eigen::Vector3d(0.0, 1.0, 0.0), 10.0, 75.0, 10.0, 32.0));

    // 10) Solid Component #4: RearShockUpperMount (dual-ear Ø10.0 mm bore at [175, 0, 625], axis [0,1,0])
    addSolidComponent(
        ws, QStringLiteral("RearShockUpperMount"),
        makeClevisBracket(Eigen::Vector3d(175.0, 0.0, 625.0), Eigen::Vector3d(0.0, 1.0, 0.0), 10.0, 30.0, 10.0, 28.0));
}

bool hasDiagCode(const std::vector<Workspace::VerifyDiagnostic>& diags, const QString& code)
{
    for (const auto& d : diags) {
        if (d.code == code) return true;
    }
    return false;
}

bool jsonHasDiagCode(const QJsonObject& verifyResult, const QString& code)
{
    for (const QJsonValue& dv : verifyResult.value(QStringLiteral("diagnostics")).toArray()) {
        if (dv.toObject().value(QStringLiteral("code")).toString() == code) return true;
    }
    return false;
}

QJsonObject sendWorkerRpcLine(QProcess& proc, const QJsonObject& req)
{
    QByteArray line = QJsonDocument(req).toJson(QJsonDocument::Compact);
    line.append('\n');
    assert(proc.write(line) == line.size());
    assert(proc.waitForBytesWritten(5000));
    while (!proc.canReadLine()) {
        assert(proc.waitForReadyRead(30000));
    }
    const QByteArray rawResp = proc.readLine().trimmed();
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(rawResp, &pe);
    assert(pe.error == QJsonParseError::NoError && doc.isObject());
    return doc.object();
}

void runHeadlessWorkerSandboxRpcSmoke(const QString& contractPath, const QJsonObject& contract)
{
    std::cout << "[P0-5 Headless Worker] tubecad_worker.exe --mode=sandbox-rpc (1 PASS + 5 Negative FAILs)...\n";
    const QString workerExe = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("tubecad_worker.exe"));
    assert(QFileInfo::exists(workerExe));

    QProcess worker;
    worker.start(workerExe, {QStringLiteral("--mode=sandbox-rpc")});
    assert(worker.waitForStarted(10000));

    int rpcId = 1;
    QJsonArray smokeCases;
    auto runWorkerCase = [&](const QString& caseName,
                             const MiniScooterConfig& cfg,
                             const QJsonObject& verifyOptsObj,
                             bool expectPass,
                             const QString& expectedFailCode) {
        Workspace::CadWorkspaceDocument ws;
        buildMiniEmotoScooterFrame(ws, cfg);
        const QJsonObject projJson = ws.serializeToJson();

        const QJsonObject loadResp = sendWorkerRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), rpcId++},
            {QStringLiteral("method"), QStringLiteral("workspace.load")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("projectJson"), projJson}}}
        });
        assert(loadResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("loaded")).toBool() == true);

        if (expectPass) {
            const QJsonObject snapResp = sendWorkerRpcLine(worker, QJsonObject{
                {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                {QStringLiteral("id"), rpcId++},
                {QStringLiteral("method"), QStringLiteral("workspace.capture_snapshot")},
                {QStringLiteral("params"), QJsonObject{{QStringLiteral("detailLevel"), QStringLiteral("Standard")}}}
            });
            const QJsonObject snapRes = snapResp.value(QStringLiteral("result")).toObject();
            assert(snapRes.contains(QStringLiteral("centerline_graph")));
            assert(snapRes.value(QStringLiteral("centerline_graph")).toObject().value(QStringLiteral("memberCount")).toInt() == 6);
        }

        const QJsonObject verResp = sendWorkerRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), rpcId++},
            {QStringLiteral("method"), QStringLiteral("sandbox.verify_candidate")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("verifyOptions"), verifyOptsObj}}}
        });
        const QJsonObject res = verResp.value(QStringLiteral("result")).toObject();
        assert(res.contains(QStringLiteral("contractCompliance")));
        if (expectPass) {
            assert(res.value(QStringLiteral("contractPassed")).toBool() == true);
            assert(res.value(QStringLiteral("pha1Passed")).toBool() == true);
            assert(res.value(QStringLiteral("dfmAllClear")).toBool() == true);
        } else {
            assert(res.value(QStringLiteral("contractPassed")).toBool() == false);
            assert(res.value(QStringLiteral("pha1Passed")).toBool() == false);
            assert(jsonHasDiagCode(res, expectedFailCode));
        }

        smokeCases.append(QJsonObject{
            {QStringLiteral("case"), caseName},
            {QStringLiteral("expectedPass"), expectPass},
            {QStringLiteral("expectedFailCode"), expectedFailCode},
            {QStringLiteral("contractPassed"), res.value(QStringLiteral("contractPassed")).toBool()},
            {QStringLiteral("pha1Passed"), res.value(QStringLiteral("pha1Passed")).toBool()},
            {QStringLiteral("dfmAllClear"), res.value(QStringLiteral("dfmAllClear")).toBool()},
            {QStringLiteral("rewardTotal"), res.value(QStringLiteral("rewardTotal")).toDouble()},
            {QStringLiteral("diagnostics"), res.value(QStringLiteral("diagnostics")).toArray()},
            {QStringLiteral("contractCompliance"), res.value(QStringLiteral("contractCompliance")).toObject()}
        });
    };

    const QJsonObject pathOpts{{QStringLiteral("contractPath"), contractPath}};
    runWorkerCase(QStringLiteral("Positive_CompliantMiniEMotoScooter"), MiniScooterConfig{}, pathOpts, true, QString());

    MiniScooterConfig neg1; neg1.headtubeShiftMm = Eigen::Vector3d(1.5, 0.0, 0.0);
    runWorkerCase(QStringLiteral("Negative1_HeadtubeShift1p5mm"), neg1, pathOpts, false, QStringLiteral("ERR_HARDPOINT_POS_EXCEEDED"));

    MiniScooterConfig neg2; neg2.swingarmAxisTiltDeg = 0.8;
    runWorkerCase(QStringLiteral("Negative2_SwingarmAxisTilt0p8deg"), neg2, pathOpts, false, QStringLiteral("ERR_HARDPOINT_AXIS_EXCEEDED"));

    MiniScooterConfig neg3; neg3.monolithicCollapse = true;
    runWorkerCase(QStringLiteral("Negative3_MonolithicCollapse"), neg3, pathOpts, false, QStringLiteral("ERR_MONOLITHIC_COLLAPSE"));

    MiniScooterConfig neg4; neg4.swingarmRightEarZOffsetMm = 0.6;
    runWorkerCase(QStringLiteral("Negative4_SwingarmCoaxiality0p6mm"), neg4, pathOpts, false, QStringLiteral("ERR_COAXIALITY_EXCEEDED"));

    QJsonObject hwTrueContract = contract;
    hwTrueContract[QStringLiteral("hardwareRelease")] = true;
    runWorkerCase(QStringLiteral("Negative5_HardwareReleaseTrueForbidden"), MiniScooterConfig{},
                  QJsonObject{{QStringLiteral("contractJson"), hwTrueContract}}, false,
                  QStringLiteral("ERR_HARDWARE_RELEASE_FORBIDDEN"));

    sendWorkerRpcLine(worker, QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), rpcId++},
        {QStringLiteral("method"), QStringLiteral("sandbox.shutdown")}
    });
    assert(worker.waitForFinished(5000));
    assert(worker.exitStatus() == QProcess::NormalExit && worker.exitCode() == 0);

    const QString smokeOutPath = qEnvironmentVariable("TUBECAD_P0_SMOKE_OUT");
    if (!smokeOutPath.isEmpty()) {
        QFileInfo(smokeOutPath).dir().mkpath(QStringLiteral("."));
        QFile f(smokeOutPath);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        const QJsonObject summary{
            {QStringLiteral("workerExe"), workerExe},
            {QStringLiteral("contractPath"), contractPath},
            {QStringLiteral("totalCases"), smokeCases.size()},
            {QStringLiteral("allAssertionsPassed"), true},
            {QStringLiteral("cases"), smokeCases}
        };
        f.write(QJsonDocument(summary).toJson(QJsonDocument::Indented));
    }
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QJsonObject contract;
    QString loadErr;
    const QString contractPath = QStringLiteral(VEHICLE_CONTRACT_PATH);
    assert(Workspace::ContractComplianceVerifier::loadContractFile(contractPath, contract, &loadErr));
    assert(!contract.isEmpty());

    // === Positive Control: Compliant Mini Step-Through Twin-Downtube E-Moto Frame ===
    {
        std::cout << "[P0-2 Positive] Compliant Mini E-Moto Frame vs VehicleContract_EMoto_v1.json...\n";
        Workspace::CadWorkspaceDocument ws;
        buildMiniEmotoScooterFrame(ws);

        Workspace::VerifyOptions opts;
        opts.contractJson = contract;
        const auto vrep = Workspace::VerifierLoop::evaluateWorkspace(ws, opts);
        if (!vrep.contractPassed || !vrep.pha1Passed) {
            for (const auto& d : vrep.diagnostics) {
                std::cerr << "  DIAG [" << d.severity.toStdString() << "] " << d.code.toStdString()
                          << " (" << d.sourceId.toStdString() << "): " << d.message.toStdString() << "\n";
            }
        }
        assert(vrep.hasContractReport);
        assert(vrep.contractPassed);
        assert(vrep.geometryValid);
        assert(vrep.pha1Passed);

        const auto crep = Workspace::ContractComplianceVerifier::evaluate(ws, contract);
        assert(crep.contractPassed && crep.diagnostics.empty());
        assert(crep.distinctTubeCount == 6 && crep.distinctSolidCount == 4);
        assert(crep.hardpoints.size() == 5);
        for (const auto& hp : crep.hardpoints) {
            assert(hp.found && hp.passed);
            assert(hp.marginMm > 0.0);
            assert(hp.marginDeg > 0.0);
            if (hp.hasBoreCheck) assert(hp.coaxialMarginMm > 0.0);
        }
        assert(crep.estimatedWheelbaseMm >= 1016.0);
    }

    // === Negative Control 1: Shift HEADTUBE +1.5 mm -> ERR_HARDPOINT_POS_EXCEEDED ===
    {
        std::cout << "[P0-2 Negative 1] Shift HEADTUBE +1.5 mm -> ERR_HARDPOINT_POS_EXCEEDED...\n";
        Workspace::CadWorkspaceDocument ws; MiniScooterConfig cfg; cfg.headtubeShiftMm = {1.5, 0.0, 0.0};
        buildMiniEmotoScooterFrame(ws, cfg);
        const auto crep = Workspace::ContractComplianceVerifier::evaluate(ws, contract);
        assert(!crep.contractPassed && hasDiagCode(crep.diagnostics, QStringLiteral("ERR_HARDPOINT_POS_EXCEEDED")));
        bool checkedMargin = false;
        for (const auto& hp : crep.hardpoints) {
            if (hp.name == QLatin1String("HEADTUBE")) { assert(!hp.passed && hp.positionErrorMm > 1.4 && hp.marginMm < -0.9); checkedMargin = true; }
        }
        assert(checkedMargin);
    }
    // === Negative Control 2: Tilt SWINGARM_PIVOT axis 0.8 deg -> ERR_HARDPOINT_AXIS_EXCEEDED ===
    {
        std::cout << "[P0-2 Negative 2] Tilt SWINGARM_PIVOT 0.8 deg -> ERR_HARDPOINT_AXIS_EXCEEDED...\n";
        Workspace::CadWorkspaceDocument ws; MiniScooterConfig cfg; cfg.swingarmAxisTiltDeg = 0.8;
        buildMiniEmotoScooterFrame(ws, cfg);
        const auto crep = Workspace::ContractComplianceVerifier::evaluate(ws, contract);
        assert(!crep.contractPassed && hasDiagCode(crep.diagnostics, QStringLiteral("ERR_HARDPOINT_AXIS_EXCEEDED")));
    }
    // === Negative Control 3: Collapse Frame into 1 Monolithic Block -> ERR_MONOLITHIC_COLLAPSE ===
    {
        std::cout << "[P0-2 Negative 3] Monolithic 1-Solid Collapse -> ERR_MONOLITHIC_COLLAPSE...\n";
        Workspace::CadWorkspaceDocument ws; MiniScooterConfig cfg; cfg.monolithicCollapse = true;
        buildMiniEmotoScooterFrame(ws, cfg);
        const auto crep = Workspace::ContractComplianceVerifier::evaluate(ws, contract);
        assert(!crep.contractPassed && hasDiagCode(crep.diagnostics, QStringLiteral("ERR_MONOLITHIC_COLLAPSE")));
    }
    // === Negative Control 4: Offset One Ear of Swingarm Pivot by 0.6 mm -> ERR_COAXIALITY_EXCEEDED ===
    {
        std::cout << "[P0-2 Negative 4] Swingarm Dual-Ear 0.6 mm Misalignment -> ERR_COAXIALITY_EXCEEDED...\n";
        Workspace::CadWorkspaceDocument ws; MiniScooterConfig cfg; cfg.swingarmRightEarZOffsetMm = 0.6;
        buildMiniEmotoScooterFrame(ws, cfg);
        const auto crep = Workspace::ContractComplianceVerifier::evaluate(ws, contract);
        assert(!crep.contractPassed && hasDiagCode(crep.diagnostics, QStringLiteral("ERR_COAXIALITY_EXCEEDED")));
    }
    // === Negative Control 5: Missing Required Fields & hardwareRelease == true ===
    {
        std::cout << "[P0-2 Negative 5] Missing Required Schema Fields & hardwareRelease=true -> Fail-Closed...\n";
        Workspace::CadWorkspaceDocument ws; buildMiniEmotoScooterFrame(ws);
        QJsonObject missingCoord = contract; missingCoord.remove(QStringLiteral("coordinateFrame"));
        const auto repMissing = Workspace::ContractComplianceVerifier::evaluate(ws, missingCoord);
        assert(!repMissing.contractPassed && hasDiagCode(repMissing.diagnostics, QStringLiteral("ERR_CONTRACT_UNMEASURED")));
        QJsonObject hwReleaseTrue = contract; hwReleaseTrue[QStringLiteral("hardwareRelease")] = true;
        const auto repHw = Workspace::ContractComplianceVerifier::evaluate(ws, hwReleaseTrue);
        assert(!repHw.contractPassed && hasDiagCode(repHw.diagnostics, QStringLiteral("ERR_HARDWARE_RELEASE_FORBIDDEN")));
    }
    // === Negative Control 6: Overall QCVN 14 Envelope Exceeded -> ERR_ENVELOPE_EXCEEDED ===
    {
        std::cout << "[P0-2 Negative 6] Oversized Length > 3000 mm -> ERR_ENVELOPE_EXCEEDED...\n";
        Workspace::CadWorkspaceDocument ws; MiniScooterConfig cfg; cfg.extraLengthMm = 2300.0;
        buildMiniEmotoScooterFrame(ws, cfg);
        const auto crep = Workspace::ContractComplianceVerifier::evaluate(ws, contract);
        assert(!crep.contractPassed && hasDiagCode(crep.diagnostics, QStringLiteral("ERR_ENVELOPE_EXCEEDED")));
    }

    // === Adversarial Controls (7..11): Mixed Bores, Asymmetric Dia, Opposing Tilt, Generic Names, Fail-Closed ===
    {
        std::cout << "[P0-2 Adversarial 7..11] Mixed Bolts + Asym Dia + Opposing Tilt + Generic Names + Fail-Closed...\n";
        auto replaceSwingarm = [](Workspace::CadWorkspaceDocument& w, const TopoDS_Shape& shp) {
            for (auto* f : w.partDocument().features()) {
                if (f && f->name() == QLatin1String("SwingarmPivotBracket")) static_cast<Model::ImportedBodyFeature*>(f)->setImportedShape(shp);
            }
            w.partDocument().recompute();
        };
        auto makeRawClevisBody = []() {
            TopoDS_Shape l = makeBox(452, 74, 297, 36, 12, 36), r = makeBox(452, -86, 297, 36, 12, 36), b = makeBox(452, -86, 289, 36, 172, 10);
            BRepAlgoAPI_Fuse f1(l, b); f1.Build(); BRepAlgoAPI_Fuse f2(f1.Shape(), r); f2.Build();
            return f2.Shape();
        };

        // 7: SwingarmPivotBracket with valid Ø14.0 pivot bores + 2 extra Ø10.0 flange bolts MUST PASS!
        Workspace::CadWorkspaceDocument wsAdv; buildMiniEmotoScooterFrame(wsAdv);
        TopoDS_Shape mixed = makeClevisBracket({470, 0, 315}, {0, 1, 0}, 14.0, 80.0, 12.0, 36.0);
        mixed = cutCylinderThrough(mixed, {470, 40, 294}, {0, 0, 1}, 5.0, 18.0);
        mixed = cutCylinderThrough(mixed, {470, -40, 294}, {0, 0, 1}, 5.0, 18.0);
        replaceSwingarm(wsAdv, mixed);
        assert(Workspace::ContractComplianceVerifier::evaluate(wsAdv, contract).contractPassed);

        // 8: Asymmetric bore diameters (13.2 + 14.8 -> mean 14.0!) MUST FAIL ERR_COAXIALITY_EXCEEDED!
        TopoDS_Shape asym = cutCylinderThrough(makeRawClevisBody(), {470, 80, 315}, {0, 1, 0}, 6.6, 24.0);
        asym = cutCylinderThrough(asym, {470, -80, 315}, {0, 1, 0}, 7.4, 24.0);
        replaceSwingarm(wsAdv, asym);
        const auto repAsym = Workspace::ContractComplianceVerifier::evaluate(wsAdv, contract);
        assert(!repAsym.contractPassed && hasDiagCode(repAsym.diagnostics, QStringLiteral("ERR_COAXIALITY_EXCEEDED")));

        // 9: Opposing ear tilt (+1 deg / -1 deg -> mean axis still [0,1,0]) MUST FAIL ERR_COAXIALITY_EXCEEDED!
        const double s1 = std::sin(1.0 * kDegToRad), c1 = std::cos(1.0 * kDegToRad);
        TopoDS_Shape opp = cutCylinderThrough(makeRawClevisBody(), {470, 80, 315}, {s1, c1, 0}, 7.0, 24.0);
        opp = cutCylinderThrough(opp, {470, -80, 315}, {-s1, c1, 0}, 7.0, 24.0);
        replaceSwingarm(wsAdv, opp);
        const auto repOpp = Workspace::ContractComplianceVerifier::evaluate(wsAdv, contract);
        assert(!repOpp.contractPassed && hasDiagCode(repOpp.diagnostics, QStringLiteral("ERR_COAXIALITY_EXCEEDED")));

        // 10: Generic names "Tube"/"Bracket" MUST NOT falsely satisfy requiredNamedRoles or HEADTUBE!
        Workspace::CadWorkspaceDocument wsGen;
        TubeCore::CutWeldMemberSpec gt; gt.name = QStringLiteral("Tube"); gt.startPoint = {0, 0, 0}; gt.endPoint = {200, 0, 0};
        wsGen.tubeAssembly().addCutWeldMember(gt);
        addSolidComponent(wsGen, QStringLiteral("Bracket"), makeBox(0, 0, 0, 50, 50, 10));
        const auto repGen = Workspace::ContractComplianceVerifier::evaluate(wsGen, contract);
        assert(!repGen.contractPassed && hasDiagCode(repGen.diagnostics, QStringLiteral("ERR_MISSING_REQUIRED_ROLE")));
        assert(hasDiagCode(repGen.diagnostics, QStringLiteral("ERR_HARDPOINT_MISSING")));

        // 11: Null QCVN envelope gate & empty contractJson via parseVerifyOptionsJson MUST Fail-Closed!
        Workspace::CadWorkspaceDocument wsGood; buildMiniEmotoScooterFrame(wsGood);
        QJsonObject nullEnv = contract;
        QJsonObject ta = nullEnv.value(QStringLiteral("tierA_HardGates")).toObject();
        QJsonObject ev = ta.value(QStringLiteral("envelopeAndRegulatory")).toObject();
        ev[QStringLiteral("overallLengthMaxMm")] = QJsonValue::Null;
        ta[QStringLiteral("envelopeAndRegulatory")] = ev; nullEnv[QStringLiteral("tierA_HardGates")] = ta;
        const auto repNullEnv = Workspace::ContractComplianceVerifier::evaluate(wsGood, nullEnv);
        assert(!repNullEnv.contractPassed && hasDiagCode(repNullEnv.diagnostics, QStringLiteral("ERR_CONTRACT_UNMEASURED")));

        const auto emptyOpts = Workspace::ContractComplianceVerifier::parseVerifyOptionsJson(
            QJsonObject{{QStringLiteral("contractJson"), QJsonObject{}}});
        const auto repEmptyRpc = Workspace::VerifierLoop::evaluateWorkspace(wsGood, emptyOpts);
        assert(repEmptyRpc.hasContractReport && !repEmptyRpc.contractPassed && !repEmptyRpc.pha1Passed);
    }

    runHeadlessWorkerSandboxRpcSmoke(contractPath, contract);

    std::cout << "[P0ContractComplianceTest] 1 POSITIVE + 6 NEGATIVE + WORKER SANDBOX-RPC SMOKE PASSED!\n";
    return 0;
}
