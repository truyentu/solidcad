// tests/Unit/test_tube_fab_dfm_tools.cpp
// Batch 11 Wave 11B Headless Tool Test:
// CornerGussetTool (+ Tab & Slot + Undo/Redo), MirrorTubeTool (+ Undo/Redo),
// WeldingJigTool (preview + atomic STL export), and TubeDfmCheckTool (Clear vs STL Collision + TIG Blocked).
#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanTransform.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <scan/ScanToolState.h>
#include <tube/TubeDfmAndJigTools.h>
#include <tube/TubeFabTools.h>
#include <tube/TubeToolSession.h>

#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <gp_Pnt.hxx>

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUndoStack>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace TubeCAD;

Eigen::Vector3d computeCom(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const gp_Pnt p = props.CentreOfMass();
    return Eigen::Vector3d(p.X(), p.Y(), p.Z());
}

void registerFabDfmTools(
    App::CommandRegistry& reg,
    const std::shared_ptr<App::TubeToolSession>& session)
{
    reg.registerTool([session]() { return std::make_unique<App::CornerGussetTool>(session); });
    reg.registerTool([session]() { return std::make_unique<App::MirrorTubeTool>(session); });
    reg.registerTool([session]() { return std::make_unique<App::WeldingJigTool>(session); });
    reg.registerTool([session]() { return std::make_unique<App::TubeDfmCheckTool>(session); });
}

void appendQuadMesh(std::vector<float>& verts, std::vector<float>& normals,
                    const Eigen::Vector3d& p0, const Eigen::Vector3d& p1,
                    const Eigen::Vector3d& p2, const Eigen::Vector3d& p3,
                    int nx = 10, int ny = 10)
{
    auto emitTri = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
        const Eigen::Vector3d n = (b - a).cross(c - a).normalized();
        verts.insert(verts.end(), {
            static_cast<float>(a.x()), static_cast<float>(a.y()), static_cast<float>(a.z()),
            static_cast<float>(b.x()), static_cast<float>(b.y()), static_cast<float>(b.z()),
            static_cast<float>(c.x()), static_cast<float>(c.y()), static_cast<float>(c.z())
        });
        normals.insert(normals.end(), {static_cast<float>(n.x()), static_cast<float>(n.y()), static_cast<float>(n.z())});
    };
    auto eval = [&](double u, double v) {
        return (1.0 - u) * (1.0 - v) * p0 + u * (1.0 - v) * p1 + u * v * p2 + (1.0 - u) * v * p3;
    };
    for (int iy = 0; iy < ny; ++iy) {
        const double v0 = static_cast<double>(iy) / ny;
        const double v1 = static_cast<double>(iy + 1) / ny;
        for (int ix = 0; ix < nx; ++ix) {
            const double u0 = static_cast<double>(ix) / nx;
            const double u1 = static_cast<double>(ix + 1) / nx;
            const Eigen::Vector3d a = eval(u0, v0), b = eval(u1, v0), c = eval(u1, v1), d = eval(u0, v1);
            emitTri(a, b, c);
            emitTri(a, c, d);
        }
    }
}

std::shared_ptr<App::ScanSessionState> makeSyntheticScanState(double roofZ, bool addTightFirewall)
{
    std::vector<float> verts, normals;
    appendQuadMesh(verts, normals,
                   {-500.0, -250.0, roofZ}, {500.0, -250.0, roofZ},
                   {500.0, 250.0, roofZ}, {-500.0, 250.0, roofZ}, 12, 8);
    if (addTightFirewall) {
        // Tight vertical wall 10 mm behind -Y outer surface of Ø38 mm CrossBar (Y = -19 -> firewall Y = -29)
        const double fwY = -29.0;
        appendQuadMesh(verts, normals,
                       {-450.0, fwY, 100.0}, {450.0, fwY, 100.0},
                       {450.0, fwY, 600.0}, {-450.0, fwY, 600.0}, 10, 8);
    }
    auto scan = std::make_shared<App::ScanSessionState>();
    scan->rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    scan->bvh = Scan::ScanBvh::build(scan->rawMesh);
    scan->transform.reset();
    assert(scan->hasRawMesh() && scan->bvh && !scan->bvh->empty());
    return scan;
}

void testCornerGussetToolWithTabAndSlot()
{
    std::cout << "[Test 1] CornerGussetTool (+ addTabAndSlot=true + PartDocument & TubeA atomic Undo/Redo)...\n";
    Model::PartDocument doc;
    auto session = std::make_shared<App::TubeToolSession>();
    session->partDocument = &doc;

    TubeCore::CutWeldMemberSpec tA;
    tA.name = QStringLiteral("LegA_48");
    tA.role = TubeCore::TubeRole::MainHoop;
    tA.startPoint = {0.0, 0.0, 0.0};
    tA.endPoint = {350.0, 0.0, 0.0};
    tA.outerDiameterMm = 48.3;
    tA.wallThicknessMm = 3.0;
    const int idA = session->assembly.addCutWeldMember(tA);

    TubeCore::CutWeldMemberSpec tB;
    tB.name = QStringLiteral("LegB_38");
    tB.role = TubeCore::TubeRole::CrossBar;
    tB.startPoint = {0.0, 0.0, 0.0};
    tB.endPoint = {0.0, 350.0, 0.0};
    tB.outerDiameterMm = 38.1;
    tB.wallThicknessMm = 2.5;
    const int idB = session->assembly.addCutWeldMember(tB);

    const double volTubeABefore = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(idA)->activeShape());
    assert(doc.bodyRegistry().activeCount() == 0);
    assert(!session->assembly.member(idA)->hasNotch);

    App::CommandRegistry reg;
    QUndoStack stack;
    registerFabDfmTools(reg, session);
    App::InteractionCoordinator coord(reg, &stack);

    assert(coord.activateTool(QStringLiteral("tube.corner_gusset")));
    coord.handlePropertyChanged(QStringLiteral("tubeAId"), QStringLiteral("#%1").arg(idA));
    coord.handlePropertyChanged(QStringLiteral("tubeBId"), QStringLiteral("#%1").arg(idB));
    coord.handlePropertyChanged(QStringLiteral("legLengthMm"), 80.0);
    coord.handlePropertyChanged(QStringLiteral("thicknessMm"), 4.0);
    coord.handlePropertyChanged(QStringLiteral("weldGapMm"), 1.0);
    coord.handlePropertyChanged(QStringLiteral("lighteningHoleDiaMm"), 20.0);
    coord.handlePropertyChanged(QStringLiteral("addTabAndSlot"), true);
    coord.handlePropertyChanged(QStringLiteral("tabWidthMm"), 20.0);
    coord.handlePropertyChanged(QStringLiteral("tabClearanceMm"), 0.10);

    const auto* metrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr && metrics->liveMetricSeverity() == App::DiagnosticSeverity::Info);
    assert(metrics->liveMetricText().contains(QStringLiteral("Tab 20 mm")));

    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeCount() == 1);
    const auto activeBodies = doc.bodyRegistry().activeBodies();
    assert(activeBodies.size() == 1 && !activeBodies.front().shape.IsNull());
    assert(BRepCheck_Analyzer(activeBodies.front().shape).IsValid() == Standard_True);
    const double gussetVol = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(activeBodies.front().shape);
    assert(gussetVol > 5000.0);

    assert(session->assembly.member(idA)->hasNotch);
    assert(BRepCheck_Analyzer(session->assembly.member(idA)->activeShape()).IsValid() == Standard_True);
    const double volTubeASlotted = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(idA)->activeShape());
    assert(volTubeASlotted < volTubeABefore - 200.0);

    // Undo removes gusset from PartDocument AND restores Tube A's unslotted solid
    assert(coord.undo());
    assert(doc.bodyRegistry().activeCount() == 0);
    assert(!session->assembly.member(idA)->hasNotch);
    const double volTubeAUndo = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(idA)->activeShape());
    assert(std::abs(volTubeAUndo - volTubeABefore) < 1e-4);

    // Redo reapplies both gusset and Tube A slot
    assert(coord.redo());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(session->assembly.member(idA)->hasNotch);
    const double volTubeARedo = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(idA)->activeShape());
    assert(std::abs(volTubeARedo - volTubeASlotted) < 1e-4);

    // F3: .tcproj v2 round-trip for in-memory ImportedBodyFeature (CornerGussetTool)
    QTemporaryDir projTmpDir;
    assert(projTmpDir.isValid());
    const QString tcprojPath = projTmpDir.filePath(QStringLiteral("corner_gusset_roundtrip.tcproj"));
    QString ioErr;
    assert(Model::ProjectSerializerV2::saveToFile(doc, Model::ProjectMetadataV2{}, tcprojPath, &ioErr));
    Model::PartDocument loadedDoc;
    Model::ProjectMetadataV2 loadedMeta;
    assert(Model::ProjectSerializerV2::loadFromFile(loadedDoc, loadedMeta, tcprojPath, &ioErr));
    loadedDoc.recompute();
    assert(loadedDoc.bodyRegistry().activeCount() == 1);
    const auto loadedBodies = loadedDoc.bodyRegistry().activeBodies();
    assert(loadedBodies.size() == 1 && loadedBodies.front().status == Model::BodyStatus::Active);
    assert(!loadedBodies.front().shape.IsNull());
    assert(BRepCheck_Analyzer(loadedBodies.front().shape).IsValid() == Standard_True);
    const double loadedGussetVol = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(loadedBodies.front().shape);
    assert(std::abs(loadedGussetVol - gussetVol) < 1e-2);

    std::cout << "  [PASS] CornerGussetTool + Tab&Slot + F3 .tcproj v2 round-trip: gussetVol=" << gussetVol
              << " -> " << loadedGussetVol << " mm3 (diff=" << std::abs(loadedGussetVol - gussetVol)
              << "), tubeAVol=(" << volTubeABefore << " -> " << volTubeASlotted << ")\n";
}

void testMirrorTubeTool()
{
    std::cout << "[Test 2] MirrorTubeTool (3-bend BentTube across YZ Plane X=0 + Undo/Redo)...\n";
    auto session = std::make_shared<App::TubeToolSession>();

    TubeCore::BentTubeSpec bent;
    bent.name = QStringLiteral("APillar_L");
    bent.role = TubeCore::TubeRole::APillarHalo;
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
    const int srcId = session->assembly.addBentTube(bent);
    assert(srcId > 0 && session->assembly.ybcTableForMember(srcId).size() == 3);
    const double srcVol = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(session->assembly.member(srcId)->activeShape());
    const Eigen::Vector3d srcCom = computeCom(session->assembly.member(srcId)->activeShape());

    App::CommandRegistry reg;
    QUndoStack stack;
    registerFabDfmTools(reg, session);
    App::InteractionCoordinator coord(reg, &stack);

    assert(coord.activateTool(QStringLiteral("tube.mirror_tube")));
    coord.handlePropertyChanged(QStringLiteral("sourceMemberId"), QStringLiteral("#%1").arg(srcId));
    coord.handlePropertyChanged(QStringLiteral("mirrorPlane"), QStringLiteral("YZ Plane (X=0)"));
    coord.handlePropertyChanged(QStringLiteral("planeOffsetMm"), 0.0);
    assert(coord.requestCommit());

    assert(session->assembly.members().size() == 2);
    const auto& mir = session->assembly.members().back();
    assert(mir.kind == TubeCore::TubeMemberKind::BentTube);
    assert(session->assembly.ybcTableForMember(mir.id).size() == 3);
    assert(BRepCheck_Analyzer(mir.activeShape()).IsValid() == Standard_True);
    const double mirVol = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(mir.activeShape());
    const Eigen::Vector3d mirCom = computeCom(mir.activeShape());
    assert(std::abs(mirVol - srcVol) / srcVol < 1e-5);
    assert(std::abs(mirCom.x() + srcCom.x()) < 1e-3);
    assert(std::abs(mirCom.y() - srcCom.y()) < 1e-3);
    assert(std::abs(mirCom.z() - srcCom.z()) < 1e-3);

    assert(coord.undo());
    assert(session->assembly.members().size() == 1);
    assert(coord.redo());
    assert(session->assembly.members().size() == 2);

    std::cout << "  [PASS] MirrorTubeTool: srcCom.x=" << srcCom.x()
              << " -> mirCom.x=" << mirCom.x() << ", volRelErr=" << std::abs(mirVol - srcVol) / srcVol << "\n";
}

void testWeldingJigTool()
{
    std::cout << "[Test 3] WeldingJigTool (preview jig shape + atomic STL export via callback)...\n";
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString outStlPath = tmpDir.filePath(QStringLiteral("tool_welding_jig.stl"));

    auto session = std::make_shared<App::TubeToolSession>();
    int visualUpdates = 0;
    QString capturedSuggestedName;
    session->onDfmVisualsChanged = [&visualUpdates]() { ++visualUpdates; };
    session->requestSaveStlPathCallback = [outStlPath, &capturedSuggestedName](const QString& suggested) {
        capturedSuggestedName = suggested;
        return outStlPath;
    };

    TubeCore::CutWeldMemberSpec h;
    h.name = QStringLiteral("Header:48/3*?\"<>|");
    h.role = TubeCore::TubeRole::MainHoop;
    h.startPoint = {-220.0, 0.0, 0.0};
    h.endPoint = {220.0, 0.0, 0.0};
    h.outerDiameterMm = 48.3;
    h.wallThicknessMm = 3.0;
    const int idA = session->assembly.addCutWeldMember(h);

    TubeCore::CutWeldMemberSpec b;
    b.name = QStringLiteral("Branch\\38|1");
    b.role = TubeCore::TubeRole::CrossBar;
    b.startPoint = {0.0, 0.0, 0.0};
    b.endPoint = {0.0, 260.0, 0.0};
    b.outerDiameterMm = 38.1;
    b.wallThicknessMm = 2.5;
    const int idB = session->assembly.addCutWeldMember(b);

    App::CommandRegistry reg;
    QUndoStack stack;
    registerFabDfmTools(reg, session);
    App::InteractionCoordinator coord(reg, &stack);

    assert(coord.activateTool(QStringLiteral("tube.welding_jig")));
    coord.handlePropertyChanged(QStringLiteral("tubeAId"), QStringLiteral("#%1").arg(idA));
    coord.handlePropertyChanged(QStringLiteral("tubeBId"), QStringLiteral("#%1").arg(idB));
    coord.handlePropertyChanged(QStringLiteral("armLengthMm"), 40.0);
    coord.handlePropertyChanged(QStringLiteral("wallThicknessMm"), 8.0);
    coord.handlePropertyChanged(QStringLiteral("fdmClearanceMm"), 0.30);
    coord.handlePropertyChanged(QStringLiteral("openSlotAngleDeg"), 110.0);
    coord.handlePropertyChanged(QStringLiteral("meshDeflectionMm"), 0.05);

    assert(!session->weldingJigPreviewShape.IsNull());
    assert(BRepCheck_Analyzer(session->weldingJigPreviewShape).IsValid() == Standard_True);
    assert(visualUpdates > 0);
    const auto* metrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr && metrics->liveMetricSeverity() == App::DiagnosticSeverity::Info);
    assert(metrics->liveMetricText().contains(QStringLiteral("FDM +0.30 mm")));

    assert(coord.requestCommit());
    assert(!capturedSuggestedName.isEmpty() && capturedSuggestedName.endsWith(QStringLiteral(".stl")));
    for (QChar bad : QStringLiteral("\\/:*?\"<>|")) {
        assert(!capturedSuggestedName.contains(bad));
    }
    assert(session->weldingJigPreviewShape.IsNull());
    const QFileInfo fi(outStlPath);
    assert(fi.exists() && fi.size() > 84);

    std::string loadErr;
    const auto loaded = Scan::ImmutableRawMesh::loadFromFile(outStlPath.toStdString(), &loadErr);
    assert(loaded && loaded->triangleCount() > 200);

    std::cout << "  [PASS] WeldingJigTool: exported " << fi.size()
              << " bytes (" << loaded->triangleCount() << " tris)\n";
}

void testTubeDfmCheckTool()
{
    std::cout << "[Test 4] TubeDfmCheckTool (Clear +20mm roof/24-24 TIG vs Penetrating -5mm roof + blocked TIG)...\n";
    Model::PartDocument doc;
    auto session = std::make_shared<App::TubeToolSession>();
    session->partDocument = &doc;

    TubeCore::BentTubeSpec hoop;
    hoop.name = QStringLiteral("MainHoop");
    hoop.role = TubeCore::TubeRole::MainHoop;
    hoop.outerDiameterMm = 48.3;
    hoop.wallThicknessMm = 3.0;
    hoop.clrMm = 145.0;
    hoop.minClampLengthMm = 75.0;
    hoop.piPoints = {{-350.0, 0.0, 0.0}, {-350.0, 0.0, 650.0}, {350.0, 0.0, 650.0}, {350.0, 0.0, 0.0}};
    const int hoopId = session->assembly.addBentTube(hoop);

    TubeCore::CutWeldMemberSpec cross;
    cross.name = QStringLiteral("CrossBar");
    cross.role = TubeCore::TubeRole::CrossBar;
    cross.startPoint = {-360.0, 0.0, 350.0};
    cross.endPoint = {360.0, 0.0, 350.0};
    cross.outerDiameterMm = 38.0;
    cross.wallThicknessMm = 2.5;
    const int crossId = session->assembly.addCutWeldMember(cross);
    assert(hoopId > 0 && crossId > 0);

    const double hoopTopZ = 650.0 + 0.5 * 48.3; // 674.15 mm

    App::CommandRegistry reg;
    QUndoStack stack;
    registerFabDfmTools(reg, session);
    App::InteractionCoordinator coord(reg, &stack);

    // 4a. Clear synthetic STL roof (+20 mm) + open TIG seam
    session->scanState = makeSyntheticScanState(hoopTopZ + 20.0, false);
    assert(coord.activateTool(QStringLiteral("tube.dfm_check")));
    const auto* clearMetrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(clearMetrics != nullptr);
    assert(clearMetrics->liveMetricSeverity() == App::DiagnosticSeverity::Info);
    assert(clearMetrics->liveMetricText().contains(QStringLiteral("DFM CLEAR")));
    assert(clearMetrics->liveMetricText().contains(QStringLiteral("24/24")));
    assert(!session->dfmMarkers.empty());
    int greenStl = 0, greenTig = 0, redAny = 0;
    for (const auto& m : session->dfmMarkers) {
        if (m.severity == 0 && !m.isTigPoint) ++greenStl;
        if (m.severity == 0 && m.isTigPoint) ++greenTig;
        if (m.severity >= 2) ++redAny;
    }
    assert(greenStl > 10 && greenTig == 24 && redAny == 0);
    std::cout << "  [PASS] Clear DFM: \"" << clearMetrics->liveMetricText().toStdString()
              << "\" (greenStl=" << greenStl << ", greenTig=" << greenTig << ")\n";
    coord.handleEscape();
    assert(session->dfmMarkers.empty());

    // 4b. Penetrating STL roof (-5 mm) + tight STL firewall blocking TIG torch
    session->scanState = makeSyntheticScanState(hoopTopZ - 5.0, true);
    assert(coord.activateTool(QStringLiteral("tube.dfm_check")));
    const auto* alertMetrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(alertMetrics != nullptr);
    assert(alertMetrics->liveMetricSeverity() == App::DiagnosticSeverity::Error);
    assert(alertMetrics->liveMetricText().contains(QStringLiteral("DFM ALERT")));
    assert(alertMetrics->liveMetricText().contains(QStringLiteral("blocked")));

    int redStl = 0, redTig = 0;
    for (const auto& m : session->dfmMarkers) {
        if (m.severity >= 2 && !m.isTigPoint) ++redStl;
        if (m.severity >= 2 && m.isTigPoint) ++redTig;
    }
    assert(redStl > 0 && redTig > 0);
    std::cout << "  [PASS] Alert DFM: \"" << alertMetrics->liveMetricText().toStdString()
              << "\" (redStl=" << redStl << ", redTig=" << redTig << ")\n";

    // Commit pins DFM markers & status; Undo clears both & fires visual sync; Redo restores both
    int dfmSyncCalls = 0;
    session->onDfmVisualsChanged = [&dfmSyncCalls]() { ++dfmSyncCalls; };
    assert(coord.requestCommit());
    assert(!session->dfmMarkers.empty());
    assert(session->lastDfmStatusText.contains(QStringLiteral("DFM ALERT")));
    assert(dfmSyncCalls >= 1);
    const int afterCommitCalls = dfmSyncCalls;
    assert(coord.undo());
    assert(session->dfmMarkers.empty());
    assert(session->lastDfmStatusText.isEmpty());
    assert(dfmSyncCalls > afterCommitCalls);
    const int afterUndoCalls = dfmSyncCalls;
    assert(coord.redo());
    assert(!session->dfmMarkers.empty());
    assert(session->lastDfmStatusText.contains(QStringLiteral("DFM ALERT")));
    assert(dfmSyncCalls > afterUndoCalls);
}

void testInlineBrepZNegativeHardening()
{
    std::cout << "[Test 5] F3 inlineBrepZ negative security & staged-rollback hardening (6 vectors)...\n";
    Model::PartDocument sentinelDoc;
    sentinelDoc.setName(QStringLiteral("SentinelDoc"));
    auto baseFeat = std::make_unique<Model::ImportedBodyFeature>(sentinelDoc.nextObjectId());
    baseFeat->setImportedShape(BRepPrimAPI_MakeBox(20.0, 20.0, 20.0).Shape());
    sentinelDoc.addFeature(std::move(baseFeat));
    sentinelDoc.recompute();
    assert(sentinelDoc.bodyRegistry().activeCount() == 1);
    const double sentinelVol = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        sentinelDoc.bodyRegistry().activeBodies().front().shape);
    assert(std::abs(sentinelVol - 8000.0) < 1e-2);

    const QJsonObject validRoot = Model::ProjectSerializerV2::serializeToJson(sentinelDoc);
    assert(validRoot.value(QStringLiteral("features")).toArray().size() == 1);

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    int caseIdx = 0;

    auto assertRejected = [&](const char* label, const QJsonValue& badInlineBrepZ) {
        ++caseIdx;
        QJsonObject root = validRoot;
        QJsonObject docObj = root.value(QStringLiteral("document")).toObject();
        docObj[QStringLiteral("name")] = QStringLiteral("MutatedCorruptDoc");
        root[QStringLiteral("document")] = docObj;

        QJsonArray feats = root.value(QStringLiteral("features")).toArray();
        QJsonObject f0 = feats[0].toObject();
        f0[QStringLiteral("inlineBrepZ")] = badInlineBrepZ;
        feats[0] = f0;
        root[QStringLiteral("features")] = feats;

        auto verifyUntouched = [&]() {
            assert(sentinelDoc.name() == QStringLiteral("SentinelDoc"));
            assert(sentinelDoc.bodyRegistry().activeCount() == 1);
            const double vol = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
                sentinelDoc.bodyRegistry().activeBodies().front().shape);
            assert(std::abs(vol - sentinelVol) < 1e-3);
        };

        QString err;
        Model::ProjectMetadataV2 meta;
        assert(!Model::ProjectSerializerV2::deserializeFromJson(root, sentinelDoc, meta, QString(), &err));
        assert(!err.isEmpty());
        verifyUntouched();

        const QString path = tmpDir.filePath(QStringLiteral("bad_brep_%1.tcproj").arg(caseIdx));
        QFile f(path);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        assert(f.write(QJsonDocument(root).toJson(QJsonDocument::Compact)) > 0);
        f.close();

        err.clear();
        assert(!Model::ProjectSerializerV2::loadFromFile(sentinelDoc, meta, path, &err));
        assert(!err.isEmpty());
        verifyUntouched();
        std::cout << "  [PASS] Rejected " << label << ": " << err.toStdString() << "\n";
    };

    assertRejected("non-string inlineBrepZ", QJsonValue(12345));
    assertRejected("invalid Base64", QJsonValue(QStringLiteral("!!!not_base64!!!")));
    const QByteArray zipBomb("\x7F\xFF\xFF\xFF\x78\x9C", 6);
    assertRejected("zip-bomb 2GiB length header", QJsonValue(QString::fromLatin1(zipBomb.toBase64())));
    const QByteArray badZlib("\x00\x00\x00\x20\xDE\xAD\xBE\xEF", 8);
    assertRejected("corrupt zlib payload", QJsonValue(QString::fromLatin1(badZlib.toBase64())));
    const QByteArray garbageZ = qCompress(QByteArrayLiteral("NOT_A_BREP_DOCUMENT"), 6);
    assertRejected("compressed non-BRep garbage", QJsonValue(QString::fromLatin1(garbageZ.toBase64())));

    std::ostringstream voss(std::ios::binary);
    BRepTools::Write(BRepBuilderAPI_MakeVertex(gp_Pnt(1.0, 2.0, 3.0)).Vertex(), voss);
    const std::string vbrep = voss.str();
    const QByteArray vertexZ = qCompress(QByteArray::fromRawData(vbrep.data(), static_cast<qsizetype>(vbrep.size())), 6);
    assertRejected("non-solid vertex B-Rep", QJsonValue(QString::fromLatin1(vertexZ.toBase64())));
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testCornerGussetToolWithTabAndSlot();
    testMirrorTubeTool();
    testWeldingJigTool();
    testTubeDfmCheckTool();
    testInlineBrepZNegativeHardening();
    std::cout << "ALL TubeFabDfmToolsTest assertions PASSED!\n";
    return 0;
}
