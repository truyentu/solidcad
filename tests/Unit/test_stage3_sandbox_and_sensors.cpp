// tests/Unit/test_stage3_sandbox_and_sensors.cpp
// Stage 3 Quantitative TDD & Deterministic Replay Suite (M-AI-05 + M-AI-06, AD-02..AD-04):
//  (A) BRepTopologyExtractor (Convex vs Concave vs Smooth + Handle <-> TopoRef v2 |dV| <= 1e-4 mm^3)
//      + CadContextSnapshot v1 (Compact | Standard | Full) + Point2CAD ScanAnalyticQueryEngine (< 5 ms)
//  (B) CpuOrthoIdShader (1024x1024 PNG, 0 occluded labels, 0 label box overlap)
//      + HlrSvgExporter (OCCT TKHLR visible + dashed hidden SVG) + VtkOffscreenSensor (ParallelProjectionOn)
//  (C) ScanSharedMemory (Zero-Copy Read-Only Shared Memory < 5 ms) cross-process with tubecad_worker
//  (D) VerifierLoop (R_total = -10.0 on broken shapes + all 5 Shop-Floor DFM Oracles ranking)
//      + tubecad_worker --mode=sandbox-rpc (JSON-RPC 2.0 / MCP) & --mode=replay-trace (Track B1 exit 0)

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanSharedMemory.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/Viewer/Sensors/VtkOffscreenSensor.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/CpuOrthoIdShader.h>
#include <TubeCAD/Workspace/FlightRecorder.h>
#include <TubeCAD/Workspace/HlrSvgExporter.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include <TubeCAD/Workspace/ScanAnalyticQueryEngine.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeShell.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>
#include <Geom_Plane.hxx>
#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>
#include <gp_Pnt.hxx>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace TubeCAD;

namespace {

constexpr double kPi = 3.14159265358979323846;

double solidVolumeMm3(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    assert(BRepCheck_Analyzer(shape).IsValid() == Standard_True);
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double v = std::abs(props.Mass());
    assert(std::isfinite(v) && v > 1e-6);
    return v;
}

void pushQuadTris(std::vector<float>& verts,
                  const Eigen::Vector3d& p0,
                  const Eigen::Vector3d& p1,
                  const Eigen::Vector3d& p2,
                  const Eigen::Vector3d& p3)
{
    auto pushTri = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
        verts.push_back(static_cast<float>(a.x())); verts.push_back(static_cast<float>(a.y())); verts.push_back(static_cast<float>(a.z()));
        verts.push_back(static_cast<float>(b.x())); verts.push_back(static_cast<float>(b.y())); verts.push_back(static_cast<float>(b.z()));
        verts.push_back(static_cast<float>(c.x())); verts.push_back(static_cast<float>(c.y())); verts.push_back(static_cast<float>(c.z()));
    };
    pushTri(p0, p1, p2);
    pushTri(p0, p2, p3);
}

// Synthetic multi-primitive raw scan mesh:
//  1) Base flange plane at z = 15.0 mm (x in [-80, 80], y in [-80, 80], hole cut under stud)
//  2) Protruding M10 stud cylinder at (-30, 20), R = 5.0 mm, z in [15.0, 38.0]
//  3) Reference chassis cylinder along X axis at (y = -45.0, z = 45.0), R = 24.15 mm, x in [-70, 70]
std::shared_ptr<const Scan::ImmutableRawMesh> buildSyntheticMultiFeatureScanMesh()
{
    std::vector<float> verts;
    verts.reserve(9 * 4000);

    const double studCx = -30.0, studCy = 20.0, studR = 5.0;
    const int gridN = 32;
    for (int ix = 0; ix < gridN; ++ix) {
        for (int iy = 0; iy < gridN; ++iy) {
            const double x0 = -80.0 + 160.0 * (static_cast<double>(ix) / gridN);
            const double x1 = -80.0 + 160.0 * (static_cast<double>(ix + 1) / gridN);
            const double y0 = -80.0 + 160.0 * (static_cast<double>(iy) / gridN);
            const double y1 = -80.0 + 160.0 * (static_cast<double>(iy + 1) / gridN);
            const double mx = 0.5 * (x0 + x1), my = 0.5 * (y0 + y1);
            if (std::hypot(mx - studCx, my - studCy) < studR + 0.6) continue;
            pushQuadTris(verts, {x0, y0, 15.0}, {x1, y0, 15.0}, {x1, y1, 15.0}, {x0, y1, 15.0});
        }
    }

    // M10 stud shaft (R = 5.0 mm, z in [15, 38])
    const int nTheta = 36, nZ = 12;
    for (int iz = 0; iz < nZ; ++iz) {
        const double z0 = 15.0 + 23.0 * (static_cast<double>(iz) / nZ);
        const double z1 = 15.0 + 23.0 * (static_cast<double>(iz + 1) / nZ);
        for (int it = 0; it < nTheta; ++it) {
            const double a0 = 2.0 * kPi * (static_cast<double>(it) / nTheta);
            const double a1 = 2.0 * kPi * (static_cast<double>(it + 1) / nTheta);
            pushQuadTris(verts,
                         {studCx + studR * std::cos(a0), studCy + studR * std::sin(a0), z0},
                         {studCx + studR * std::cos(a1), studCy + studR * std::sin(a1), z0},
                         {studCx + studR * std::cos(a1), studCy + studR * std::sin(a1), z1},
                         {studCx + studR * std::cos(a0), studCy + studR * std::sin(a0), z1});
        }
    }

    // Chassis tube along X at (y = -45, z = 45), R = 24.15 mm
    const double cylY = -45.0, cylZ = 45.0, cylR = 24.15;
    const int nX = 24, nCylTheta = 40;
    for (int ix = 0; ix < nX; ++ix) {
        const double x0 = -70.0 + 140.0 * (static_cast<double>(ix) / nX);
        const double x1 = -70.0 + 140.0 * (static_cast<double>(ix + 1) / nX);
        for (int it = 0; it < nCylTheta; ++it) {
            const double a0 = 2.0 * kPi * (static_cast<double>(it) / nCylTheta);
            const double a1 = 2.0 * kPi * (static_cast<double>(it + 1) / nCylTheta);
            // Outward normal on cylinder around +X: p0(x0,a0), p1(x1,a0), p2(x1,a1), p3(x0,a1) -> (p1-p0)x(p2-p0) = (+dx,0,0)x(0,-sin,cos)*dtheta = (0,-cos,-sin)? Flip order for outward normal!
            pushQuadTris(verts,
                         {x0, cylY + cylR * std::cos(a0), cylZ + cylR * std::sin(a0)},
                         {x0, cylY + cylR * std::cos(a1), cylZ + cylR * std::sin(a1)},
                         {x1, cylY + cylR * std::cos(a1), cylZ + cylR * std::sin(a1)},
                         {x1, cylY + cylR * std::cos(a0), cylZ + cylR * std::sin(a0)});
        }
    }

    auto mesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), {}, true);
    assert(mesh && !mesh->empty());
    return mesh;
}

// Builds a clean parametric L-bracket in doc:
// Profile on XY plane: (0,0)->(80,0)->(80,12)->(12,12)->(12,65)->(0,65), extruded +50 mm in Z.
Model::ExtrudeFeature* buildParametricLBracket(Model::PartDocument& doc, double depthMm = 50.0)
{
    auto* sk = doc.addSketch(Geometry::Plane::XY());
    auto* p0 = sk->addPoint(0.0, 0.0);
    auto* p1 = sk->addPoint(80.0, 0.0);
    auto* p2 = sk->addPoint(80.0, 12.0);
    auto* p3 = sk->addPoint(12.0, 12.0);
    auto* p4 = sk->addPoint(12.0, 65.0);
    auto* p5 = sk->addPoint(0.0, 65.0);
    auto* l0 = sk->addLine(p0, p1);
    auto* l1 = sk->addLine(p1, p2);
    auto* l2 = sk->addLine(p2, p3);
    auto* l3 = sk->addLine(p3, p4);
    auto* l4 = sk->addLine(p4, p5);
    auto* l5 = sk->addLine(p5, p0);
    sk->addFixedConstraint(p0->id());
    sk->addHorizontalConstraint(l0->id());
    sk->addVerticalConstraint(l1->id());
    sk->addHorizontalConstraint(l2->id());
    sk->addVerticalConstraint(l3->id());
    sk->addHorizontalConstraint(l4->id());
    sk->addVerticalConstraint(l5->id());
    sk->addDistanceConstraint(p0->id(), p1->id(), 80.0);
    sk->addDistanceConstraint(p1->id(), p2->id(), 12.0);
    sk->addDistanceConstraint(p3->id(), p0->id(), std::hypot(12.0, 12.0));
    sk->addDistanceConstraint(p0->id(), p5->id(), 65.0);
    sk->addDistanceConstraint(p4->id(), p5->id(), 12.0);
    sk->solve();

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setName(QStringLiteral("LBracketBase"));
    ext->setSketch(sk);
    ext->setDepth(depthMm);
    auto* rawExt = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();
    assert(rawExt->isValid() && !rawExt->shape().IsNull());
    return rawExt;
}

QString findWorkerExePath()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString cand = QDir(appDir).filePath(QStringLiteral("tubecad_worker.exe"));
    assert(QFileInfo::exists(cand));
    return cand;
}

QJsonObject sendRpcLine(QProcess& proc, const QJsonObject& req)
{
    QByteArray payload = QJsonDocument(req).toJson(QJsonDocument::Compact);
    payload.append('\n');
    assert(proc.write(payload) == payload.size());
    proc.waitForBytesWritten(3000);
    while (!proc.canReadLine()) {
        assert(proc.waitForReadyRead(10000));
    }
    const QByteArray line = proc.readLine().trimmed();
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    assert(err.error == QJsonParseError::NoError && doc.isObject());
    return doc.object();
}

// ============================================================================
// Suite A: BRepTopologyExtractor + Handle <-> TopoRef v2 + CadContextSnapshot + Point2CAD
// ============================================================================
void runSuiteA_TopologySnapshotAndAnalyticScan()
{
    std::cout << "[Suite A] BRepTopologyExtractor, Handle <-> TopoRef v2, CadContextSnapshot v1 & Point2CAD...\n";

    // A1. Raw L-bracket topology: verify exact Concave inner corner vs Convex outer corners
    {
        Workspace::CadWorkspaceDocument ws;
        auto* baseExt = buildParametricLBracket(ws.partDocument(), 50.0);

        const auto rawTopo = Workspace::BRepTopologyExtractor::extract(ws);
        const auto* b1 = rawTopo.findEntity(QStringLiteral("B1"));
        assert(b1 != nullptr);
        assert(b1->faces.size() == 8);  // 6 side walls + top cap + bottom cap
        assert(b1->edges.size() == 18); // 6 vertical + 6 top + 6 bottom

        QString concaveInnerEdgeHandle;
        QString convexOuterEdgeHandle;
        int concaveCount = 0;
        int convexCount = 0;
        for (const auto& e : b1->edges) {
            if (e.convexity == Model::DihedralConvexity::Concave) {
                ++concaveCount;
                assert(std::abs(e.dihedralDeg - 270.0) <= 1.0);
                assert(std::abs(e.normalAngleDeg - 90.0) <= 1.0);
                // Pick the vertical concave inner corner at x=12, y=12, z in [0,50]
                if (std::abs(e.centroidMm.x() - 12.0) <= 0.5 &&
                    std::abs(e.centroidMm.y() - 12.0) <= 0.5 &&
                    std::abs(e.lengthMm - 50.0) <= 0.5) {
                    concaveInnerEdgeHandle = e.id;
                }
            } else if (e.convexity == Model::DihedralConvexity::Convex) {
                ++convexCount;
                assert(std::abs(e.dihedralDeg - 90.0) <= 1.0);
                // Pick vertical outer corner at x=80, y=0, z in [0,50]
                if (std::abs(e.centroidMm.x() - 80.0) <= 0.5 &&
                    std::abs(e.centroidMm.y() - 0.0) <= 0.5 &&
                    std::abs(e.lengthMm - 50.0) <= 0.5) {
                    convexOuterEdgeHandle = e.id;
                }
            }
        }
        assert(concaveCount == 1);
        assert(convexCount == 17);
        assert(!concaveInnerEdgeHandle.isEmpty());
        assert(!convexOuterEdgeHandle.isEmpty());

        // Bidirectional lossless Handle <-> TopoRef v2 check
        const auto concaveRefOpt = rawTopo.lookupTopoRef(concaveInnerEdgeHandle);
        const auto convexRefOpt = rawTopo.lookupTopoRef(convexOuterEdgeHandle);
        assert(concaveRefOpt.has_value() && concaveRefOpt->isValidRef());
        assert(convexRefOpt.has_value() && convexRefOpt->isValidRef());
        assert(rawTopo.lookupHandle(*concaveRefOpt, ws) == concaveInnerEdgeHandle);
        assert(rawTopo.lookupHandle(*convexRefOpt, ws) == convexOuterEdgeHandle);

        // Round-trip comparison: Direct TopoRef v2 vs AI String Handle ("B1.E*") in CadTransaction!
        auto wsDirect = ws.forkForSinglePreview();
        auto wsHandle = ws.forkForSinglePreview();

        // Direct path
        {
            Model::CadTransaction tx1;
            tx1.txId = QStringLiteral("tx-direct-fillet");
            tx1.actor = Model::CadActorKind::AiCoPilot;
            Model::ParamBag fb;
            fb.setObjectRef(QStringLiteral("baseFeatureId"), baseExt->id());
            fb.setLength(QStringLiteral("radiusMm"), 4.0);
            fb.setBool(QStringLiteral("tangentPropagation"), false);
            fb.setBool(QStringLiteral("filletAllEdges"), false);
            fb.setTopoRefList(QStringLiteral("edgeRefs"), {*concaveRefOpt});
            tx1.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.fillet"), QStringLiteral("InnerFillet"), fb});
            QString err;
            assert(wsDirect->executeTransaction(tx1, nullptr, &err));

            const int filletFeatId = wsDirect->partDocument().features().back()->id();
            Model::CadTransaction tx2;
            tx2.txId = QStringLiteral("tx-direct-chamfer");
            Model::ParamBag cb;
            cb.setObjectRef(QStringLiteral("baseFeatureId"), filletFeatId);
            cb.setLength(QStringLiteral("distanceMm"), 2.5);
            cb.setBool(QStringLiteral("tangentPropagation"), false);
            cb.setBool(QStringLiteral("chamferAllEdges"), false);
            cb.setTopoRefList(QStringLiteral("edgeRefs"), {*convexRefOpt});
            tx2.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.chamfer"), QStringLiteral("OuterChamfer"), cb});
            assert(wsDirect->executeTransaction(tx2, nullptr, &err));
        }

        // Handle JSON path (AI specifies ONLY "B1.E*" string handles!)
        {
            QJsonObject tx1Json{
                {QStringLiteral("txId"), QStringLiteral("tx-handle-fillet")},
                {QStringLiteral("actor"), QStringLiteral("AiCoPilot")},
                {QStringLiteral("ops"), QJsonArray{
                    QJsonObject{
                        {QStringLiteral("op"), QStringLiteral("CreateFeatureOp")},
                        {QStringLiteral("featureId"), -1},
                        {QStringLiteral("typeId"), QStringLiteral("solid.fillet")},
                        {QStringLiteral("name"), QStringLiteral("InnerFillet")},
                        {QStringLiteral("params"), QJsonObject{
                            {QStringLiteral("baseFeatureId"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("ObjectIdRef")}, {QStringLiteral("val"), baseExt->id()}}},
                            {QStringLiteral("radiusMm"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("LengthMm")}, {QStringLiteral("val"), 4.0}}},
                            {QStringLiteral("tangentPropagation"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("Boolean")}, {QStringLiteral("val"), false}}},
                            {QStringLiteral("filletAllEdges"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("Boolean")}, {QStringLiteral("val"), false}}},
                            {QStringLiteral("edgeRefs"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("TopoRefList")}, {QStringLiteral("val"), QJsonArray{concaveInnerEdgeHandle}}}}
                        }}
                    }
                }}
            };
            Model::CadTransaction tx1;
            QString err;
            assert(Model::CadTransaction::fromJson(tx1Json, tx1, &err));
            assert(wsHandle->executeTransaction(tx1, nullptr, &err));

            // Re-extract topology after Fillet to verify Smooth tangent edges & Hole/Chamfer!
            const auto postFilletTopo = Workspace::BRepTopologyExtractor::extract(*wsHandle);
            const auto* b1AfterFillet = postFilletTopo.findEntity(QStringLiteral("B1"));
            assert(b1AfterFillet != nullptr);
            int smoothCount = 0;
            QString updatedOuterConvexHandle;
            for (const auto& e : b1AfterFillet->edges) {
                if (e.convexity == Model::DihedralConvexity::Smooth) ++smoothCount;
                if (e.convexity == Model::DihedralConvexity::Convex &&
                    std::abs(e.centroidMm.x() - 80.0) <= 0.5 &&
                    std::abs(e.centroidMm.y() - 0.0) <= 0.5 &&
                    std::abs(e.lengthMm - 50.0) <= 0.5) {
                    updatedOuterConvexHandle = e.id;
                }
            }
            assert(smoothCount >= 2); // Two G1 tangent fillet-to-plane rails!
            assert(!updatedOuterConvexHandle.isEmpty());

            const int filletFeatId = wsHandle->partDocument().features().back()->id();
            Model::CadTransaction tx2;
            tx2.txId = QStringLiteral("tx-handle-chamfer");
            Model::ParamBag cb;
            cb.setObjectRef(QStringLiteral("baseFeatureId"), filletFeatId);
            cb.setLength(QStringLiteral("distanceMm"), 2.5);
            cb.setBool(QStringLiteral("tangentPropagation"), false);
            cb.setBool(QStringLiteral("chamferAllEdges"), false);
            cb.set(QStringLiteral("edgeRefs"), Model::ParamValue::fromTopoHandleList({updatedOuterConvexHandle}));
            tx2.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.chamfer"), QStringLiteral("OuterChamfer"), cb});
            assert(wsHandle->executeTransaction(tx2, nullptr, &err));

            // Add a through-hole on base flange (x=50, y=6, z=25 along -Y) + a BentTube T1
            const int chamferFeatId = wsHandle->partDocument().features().back()->id();
            auto hw = std::make_unique<Model::HoleWizardFeature>(wsHandle->partDocument().nextObjectId());
            hw->setName(QStringLiteral("M8ThroughHole"));
            hw->setTargetBody(wsHandle->partDocument().feature(chamferFeatId));
            hw->setBoltSize(QStringLiteral("M8"));
            hw->setEntryPoint(Eigen::Vector3d(50.0, 12.0, 25.0));
            hw->setHoleAxis(Eigen::Vector3d(0.0, -1.0, 0.0));
            hw->setThroughAll(true);
            wsHandle->partDocument().addFeature(std::move(hw));
            wsHandle->partDocument().recompute();

            TubeCore::BentTubeSpec tubeSpec;
            tubeSpec.name = QStringLiteral("RollBar_1");
            tubeSpec.outerDiameterMm = 48.3;
            tubeSpec.wallThicknessMm = 3.0;
            tubeSpec.clrMm = 145.0;
            tubeSpec.minClampLengthMm = 75.0;
            tubeSpec.piPoints = {{0.0, -120.0, 0.0}, {0.0, -120.0, 320.0}, {320.0, -120.0, 320.0}};
            assert(wsHandle->tubeAssembly().addBentTube(tubeSpec) > 0);

            const auto fullTopo = Workspace::BRepTopologyExtractor::extract(*wsHandle);
            assert(fullTopo.findEntity(QStringLiteral("B1")) != nullptr);
            assert(fullTopo.findEntity(QStringLiteral("T1")) != nullptr);
            bool sawCircleEdge = false;
            bool sawCylFace = false;
            for (const auto& f : fullTopo.findEntity(QStringLiteral("B1"))->faces) {
                if (f.surfType == QLatin1String("Cylinder")) sawCylFace = true;
            }
            for (const auto& e : fullTopo.findEntity(QStringLiteral("B1"))->edges) {
                if (e.curveType == QLatin1String("Circle") && e.isClosed) sawCircleEdge = true;
            }
            assert(sawCylFace && sawCircleEdge);

            // Negative handle test: bogus handle rejected cleanly without mutating document
            Model::CadTransaction badTx;
            badTx.txId = QStringLiteral("tx-bad-handle");
            Model::ParamBag badBag;
            badBag.setObjectRef(QStringLiteral("baseFeatureId"), chamferFeatId);
            badBag.setLength(QStringLiteral("radiusMm"), 1.0);
            badBag.set(QStringLiteral("edgeRefs"), Model::ParamValue::fromTopoHandleList({QStringLiteral("B99.E999")}));
            badTx.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.fillet"), QStringLiteral("Bad"), badBag});
            QString badErr;
            assert(!wsHandle->executeTransaction(badTx, nullptr, &badErr));
            assert(badErr.contains(QLatin1String("ERR_UNKNOWN_TOPO_HANDLE")));
        }

        // Compare volumes before HoleWizard (rebuild wsHandle comparison copy without hole)
        {
            auto wsHandleCmp = ws.forkForSinglePreview();
            Model::CadTransaction tx1;
            Model::ParamBag fb;
            fb.setObjectRef(QStringLiteral("baseFeatureId"), baseExt->id());
            fb.setLength(QStringLiteral("radiusMm"), 4.0);
            fb.setBool(QStringLiteral("tangentPropagation"), false);
            fb.setBool(QStringLiteral("filletAllEdges"), false);
            fb.set(QStringLiteral("edgeRefs"), Model::ParamValue::fromTopoHandleList({concaveInnerEdgeHandle}));
            tx1.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.fillet"), QStringLiteral("F"), fb});
            assert(wsHandleCmp->executeTransaction(tx1));

            const auto midTopo = Workspace::BRepTopologyExtractor::extract(*wsHandleCmp);
            QString convH;
            for (const auto& e : midTopo.findEntity(QStringLiteral("B1"))->edges) {
                if (e.convexity == Model::DihedralConvexity::Convex &&
                    std::abs(e.centroidMm.x() - 80.0) <= 0.5 &&
                    std::abs(e.centroidMm.y() - 0.0) <= 0.5 &&
                    std::abs(e.lengthMm - 50.0) <= 0.5) convH = e.id;
            }
            Model::CadTransaction tx2;
            Model::ParamBag cb;
            cb.setObjectRef(QStringLiteral("baseFeatureId"), wsHandleCmp->partDocument().features().back()->id());
            cb.setLength(QStringLiteral("distanceMm"), 2.5);
            cb.setBool(QStringLiteral("tangentPropagation"), false);
            cb.setBool(QStringLiteral("chamferAllEdges"), false);
            cb.set(QStringLiteral("edgeRefs"), Model::ParamValue::fromTopoHandleList({convH}));
            tx2.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.chamfer"), QStringLiteral("C"), cb});
            assert(wsHandleCmp->executeTransaction(tx2));

            const double vDirect = solidVolumeMm3(wsDirect->partDocument().shape());
            const double vHandle = solidVolumeMm3(wsHandleCmp->partDocument().shape());
            assert(std::abs(vDirect - vHandle) <= 1e-4);
        }
    }

    // A2. Point2CAD Analytic Scan Queries (< 5 ms) & 4-Tier CadContextSnapshot (Compact < Standard < Full)
    {
        auto rawMesh = buildSyntheticMultiFeatureScanMesh();
        auto bvh = Scan::ScanBvh::build(rawMesh);
        Workspace::CadWorkspaceDocument ws;
        ws.setRawScanResources(rawMesh, bvh);
        buildParametricLBracket(ws.partDocument(), 40.0);

        // 1. scan.fit_plane
        const auto planeRes = Workspace::ScanAnalyticQueryEngine::executeJson(ws, QJsonObject{
            {QStringLiteral("queryType"), QStringLiteral("scan.fit_plane")},
            {QStringLiteral("seedPointWorld"), QJsonArray{25.0, 25.0, 15.0}},
            {QStringLiteral("radiusMm"), 22.0}
        });
        assert(planeRes.valid && planeRes.elapsedMs < 5.0);
        assert(std::abs(planeRes.originOrPointMm.z() - 15.0) <= 0.05);
        assert(std::abs(std::abs(planeRes.normalOrAxis.z()) - 1.0) <= 1e-3);

        // 2. scan.fit_cylinder
        const auto cylRes = Workspace::ScanAnalyticQueryEngine::executeJson(ws, QJsonObject{
            {QStringLiteral("queryType"), QStringLiteral("scan.fit_cylinder")},
            {QStringLiteral("seedPointWorld"), QJsonArray{0.0, -45.0, 45.0 + 24.15}},
            {QStringLiteral("radiusMm"), 35.0}
        });
        assert(cylRes.valid && cylRes.elapsedMs < 5.0);
        assert(std::abs(cylRes.radiusMm - 24.15) <= 0.1);
        assert(std::abs(std::abs(cylRes.normalOrAxis.x()) - 1.0) <= 0.02);

        // 3. scan.extract_stud
        const auto studRes = Workspace::ScanAnalyticQueryEngine::executeJson(ws, QJsonObject{
            {QStringLiteral("queryType"), QStringLiteral("scan.extract_stud")},
            {QStringLiteral("seedPointWorld"), QJsonArray{-30.0, 20.0, 26.0}},
            {QStringLiteral("radiusMm"), 22.0}
        });
        assert(studRes.valid && studRes.elapsedMs < 5.0);
        assert(std::abs(studRes.radiusMm - 5.0) <= 0.15);
        assert(studRes.suggestedThread == QLatin1String("M10"));
        assert((studRes.originOrPointMm - Eigen::Vector3d(-30.0, 20.0, 15.0)).norm() <= 0.25);

        // 4. scan.raycast
        const auto rayRes = Workspace::ScanAnalyticQueryEngine::executeJson(ws, QJsonObject{
            {QStringLiteral("queryType"), QStringLiteral("scan.raycast")},
            {QStringLiteral("seedPointWorld"), QJsonArray{30.0, 30.0, 100.0}},
            {QStringLiteral("directionWorld"), QJsonArray{0.0, 0.0, -1.0}}
        });
        assert(rayRes.valid && rayRes.hit && rayRes.elapsedMs < 5.0);
        assert(std::abs(rayRes.originOrPointMm.z() - 15.0) <= 1e-3);

        // 5. scan.live_section
        const auto secRes = Workspace::ScanAnalyticQueryEngine::executeJson(ws, QJsonObject{
            {QStringLiteral("queryType"), QStringLiteral("scan.live_section")},
            {QStringLiteral("seedPointWorld"), QJsonArray{0.0, 0.0, 25.0}},
            {QStringLiteral("directionWorld"), QJsonArray{1.0, 0.0, 0.0}},
            {QStringLiteral("rdpTolMm"), 0.1}
        });
        assert(secRes.valid && secRes.polylineCount >= 1 && secRes.elapsedMs < 5.0);

        // 6. CadContextSnapshot v1 across Compact / Standard / Full
        Workspace::SnapshotCaptureOptions optC{Workspace::SnapshotDetailLevel::Compact};
        Workspace::SnapshotCaptureOptions optS{Workspace::SnapshotDetailLevel::Standard};
        Workspace::SnapshotCaptureOptions optF{Workspace::SnapshotDetailLevel::Full};
        const QByteArray bytesC = QJsonDocument(Workspace::CadContextSnapshotBuilder::capture(ws, optC).toJson()).toJson(QJsonDocument::Compact);
        const QByteArray bytesS = QJsonDocument(Workspace::CadContextSnapshotBuilder::capture(ws, optS).toJson()).toJson(QJsonDocument::Compact);
        const QByteArray bytesF = QJsonDocument(Workspace::CadContextSnapshotBuilder::capture(ws, optF).toJson()).toJson(QJsonDocument::Compact);
        const QJsonObject snapObj = QJsonDocument::fromJson(bytesS).object();
        assert(snapObj.value(QStringLiteral("schemaVersion")).toString() == QLatin1String("cad_context_snapshot.v1"));
        assert(snapObj.contains(QStringLiteral("globalAndScan")));
        assert(snapObj.contains(QStringLiteral("parametricDag")));
        assert(snapObj.contains(QStringLiteral("brepWingedGraph")));
        assert(snapObj.contains(QStringLiteral("visualSensors")));
        assert(snapObj.contains(QStringLiteral("structuredDiagnostics")));
        assert(bytesC.size() < bytesS.size() && bytesS.size() < bytesF.size());
    }
    std::cout << "[Suite A] PASS\n";
}

// ============================================================================
// Suite B: CpuOrthoIdShader (Occlusion + Anti-Overlap) + HlrSvgExporter + VtkOffscreenSensor
// ============================================================================
void runSuiteB_VisualSensors()
{
    std::cout << "[Suite B] CpuOrthoIdShader, HlrSvgExporter (TKHLR) & VtkOffscreenSensor...\n";
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    Workspace::CadWorkspaceDocument ws;
    // Body #1: Large front shield wall x in [-50, 50], y in [-50, 50], z in [20, 35] + through hole
    {
        auto* sk1 = ws.partDocument().addSketch(Geometry::Plane(Geometry::Point3(0, 0, 20), Geometry::Vector3::unitZ()));
        auto* p0 = sk1->addPoint(-50, -50);
        auto* p1 = sk1->addPoint(50, -50);
        auto* p2 = sk1->addPoint(50, 50);
        auto* p3 = sk1->addPoint(-50, 50);
        sk1->addLine(p0, p1); sk1->addLine(p1, p2); sk1->addLine(p2, p3); sk1->addLine(p3, p0);
        auto ext1 = std::make_unique<Model::ExtrudeFeature>(ws.partDocument().nextObjectId());
        ext1->setName(QStringLiteral("FrontShieldWall"));
        ext1->setSketch(sk1);
        ext1->setDepth(15.0);
        auto* ext1Raw = ext1.get();
        ws.partDocument().addFeature(std::move(ext1));
        ws.partDocument().recompute();

        // Add off-center blind/through hole at (30, 30, 35) so TKHLR Side/Top views have dashed hidden lines!
        auto hw = std::make_unique<Model::HoleWizardFeature>(ws.partDocument().nextObjectId());
        hw->setName(QStringLiteral("HiddenHole"));
        hw->setTargetBody(ext1Raw);
        hw->setBoltSize(QStringLiteral("M12"));
        hw->setEntryPoint(Eigen::Vector3d(30.0, 30.0, 35.0));
        hw->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
        hw->setThroughAll(true);
        ws.partDocument().addFeature(std::move(hw));
    }

    // Body #2: Smaller rear block x in [-15, 15], y in [-15, 15], z in [-35, -15]
    // Completely occluded behind Body #1 in Front view (+Z eye), yet clearly visible in Top (+Y) & Right (+X)!
    {
        auto* sk2 = ws.partDocument().addSketch(Geometry::Plane(Geometry::Point3(0, 0, -35), Geometry::Vector3::unitZ()));
        auto* p0 = sk2->addPoint(-15, -15);
        auto* p1 = sk2->addPoint(15, -15);
        auto* p2 = sk2->addPoint(15, 15);
        auto* p3 = sk2->addPoint(-15, 15);
        sk2->addLine(p0, p1); sk2->addLine(p1, p2); sk2->addLine(p2, p3); sk2->addLine(p3, p0);
        auto ext2 = std::make_unique<Model::ExtrudeFeature>(ws.partDocument().nextObjectId());
        ext2->setName(QStringLiteral("RearHiddenBlock"));
        ext2->setSketch(sk2);
        ext2->setDepth(20.0);
        ext2->setMergeResult(false);
        ws.partDocument().addFeature(std::move(ext2));
    }

    // Tube Member T1 above y = 75
    {
        TubeCore::CutWeldMemberSpec cw;
        cw.name = QStringLiteral("TopBraceTube");
        cw.startPoint = Eigen::Vector3d(-45.0, 75.0, 0.0);
        cw.endPoint = Eigen::Vector3d(45.0, 75.0, 0.0);
        cw.outerDiameterMm = 38.0;
        cw.wallThicknessMm = 2.5;
        assert(ws.tubeAssembly().addCutWeldMember(cw) > 0);
    }
    ws.partDocument().recompute();
    assert(ws.partDocument().bodyRegistry().activeCount() == 2);

    const QString pngPath = QDir(tmpDir.path()).filePath(QStringLiteral("ortho_2x2.png"));
    const auto orthoRep = Workspace::CpuOrthoIdShader::renderQuadSheet(ws, pngPath);
    assert(orthoRep.success);
    assert(orthoRep.width == 1024 && orthoRep.height == 1024);
    assert(QFileInfo::exists(pngPath) && QFileInfo(pngPath).size() > 1024);
    assert(orthoRep.pngBytes.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8)));

    int decW = 0, decH = 0, nonBg = 0;
    assert(orthoRep.verifyDecodedPng(&decW, &decH, &nonBg));
    assert(decW == 1024 && decH == 1024 && nonBg > 10000);

    QImage qimg;
    assert(qimg.loadFromData(orthoRep.pngBytes, "PNG"));
    assert(qimg.width() == 1024 && qimg.height() == 1024);

    // Verify ZERO labels for occluded B2 in Front view, while B2 IS visible in Top/Right!
    for (const auto& lbl : orthoRep.placedLabels) {
        if (lbl.viewId == QLatin1String("front")) {
            assert(!lbl.handle.startsWith(QLatin1String("B2")));
        }
    }
    const auto frontOccIt = orthoRep.occludedFacesByView.find(QStringLiteral("front"));
    assert(frontOccIt != orthoRep.occludedFacesByView.end());
    bool sawB2OccludedInFront = false;
    for (const QString& fh : frontOccIt->second) {
        if (fh.startsWith(QLatin1String("B2.F"))) sawB2OccludedInFront = true;
    }
    assert(sawB2OccludedInFront);

    const auto topVisIt = orthoRep.visibleFacesByView.find(QStringLiteral("top"));
    assert(topVisIt != orthoRep.visibleFacesByView.end());
    bool sawB2VisibleInTop = false;
    for (const QString& fh : topVisIt->second) {
        if (fh.startsWith(QLatin1String("B2.F"))) sawB2VisibleInTop = true;
    }
    assert(sawB2VisibleInTop);

    // Verify 0 label box overlaps inside every view tile!
    for (std::size_t i = 0; i < orthoRep.placedLabels.size(); ++i) {
        for (std::size_t j = i + 1; j < orthoRep.placedLabels.size(); ++j) {
            const auto& a = orthoRep.placedLabels[i];
            const auto& b = orthoRep.placedLabels[j];
            if (a.viewId != b.viewId) continue;
            const bool disjoint = (a.rectX + a.rectW <= b.rectX) ||
                                  (b.rectX + b.rectW <= a.rectX) ||
                                  (a.rectY + a.rectH <= b.rectY) ||
                                  (b.rectY + b.rectH <= a.rectY);
            assert(disjoint);
        }
    }

    // OCCT TKHLR SVG Exporter
    const QString svgPath = QDir(tmpDir.path()).filePath(QStringLiteral("ortho_hlr.svg"));
    const auto svgRep = Workspace::HlrSvgExporter::exportQuadSheetSvg(ws, svgPath);
    assert(svgRep.success);
    assert(QFileInfo::exists(svgPath) && QFileInfo(svgPath).size() > 512);
    assert(svgRep.visibleSegmentCount > 0);
    assert(svgRep.hiddenSegmentCount > 0);
    assert(svgRep.svgContent.contains(QLatin1String("class=\"hlr-visible\"")));
    assert(svgRep.svgContent.contains(QLatin1String("class=\"hlr-hidden\"")));
    assert(svgRep.svgContent.contains(QLatin1String("stroke-dasharray")));

    // Layer 3 VtkOffscreenSensor guard + optional OpenGL smoke
    const auto nullVtk = Viewer::VtkOffscreenSensor::captureRenderWindowOrtho(
        nullptr, QDir(tmpDir.path()).filePath(QStringLiteral("null_vtk.png")));
    assert(!nullVtk.success);

    const QString vtkPngPath = QDir(tmpDir.path()).filePath(QStringLiteral("vtk_ortho.png"));
    const auto vtkRes = Viewer::VtkOffscreenSensor::captureSyntheticBoxOrtho(vtkPngPath, 256, 256);
    if (vtkRes.success) {
        assert(vtkRes.usedParallelProjection);
        assert(QFileInfo::exists(vtkPngPath) && QFileInfo(vtkPngPath).size() > 256);
    }

    std::cout << "[Suite B] PASS\n";
}

// ============================================================================
// Suite C: Read-Only Shared Memory ImmutableRawMesh + ScanBvh -> Child tubecad_worker
// ============================================================================
void runSuiteC_SharedMemoryCrossProcess()
{
    std::cout << "[Suite C] Read-Only Shared Memory ImmutableRawMesh + ScanBvh -> tubecad_worker...\n";
    auto rawMesh = buildSyntheticMultiFeatureScanMesh();
    auto bvh = Scan::ScanBvh::build(rawMesh);

    const std::string shmName = "TubeCAD_Stage3_Shm_" +
        QUuid::createUuid().toString(QUuid::Id128).toStdString();
    std::string pubErr;
    auto publisher = Scan::ScanSharedMemoryPublisher::publish(shmName, *rawMesh, *bvh, &pubErr);
    assert(publisher != nullptr && pubErr.empty());
    assert(publisher->contentDigest64() == rawMesh->contentDigest64());

    // In-process read-only attach check (< 5 ms, zero-copy)
    const auto localAttach = Scan::ScanSharedMemoryClient::attachReadOnly(shmName);
    assert(localAttach.valid);
    assert(localAttach.attachTimeMs < 5.0);
    assert(localAttach.mesh && localAttach.mesh->isSharedMemoryMapped());
    assert(localAttach.bvh && localAttach.bvh->isSharedMemoryMapped());
    assert(localAttach.mesh->contentDigest64() == rawMesh->contentDigest64());
    assert(localAttach.bvh->nodeCount() == bvh->nodeCount());

    // Reference in-process query results
    Workspace::CadWorkspaceDocument refWs;
    refWs.setRawScanResources(rawMesh, bvh);
    const QJsonObject planeReq{
        {QStringLiteral("queryType"), QStringLiteral("scan.fit_plane")},
        {QStringLiteral("seedPointWorld"), QJsonArray{25.0, 25.0, 15.0}},
        {QStringLiteral("radiusMm"), 22.0}
    };
    const QJsonObject studReq{
        {QStringLiteral("queryType"), QStringLiteral("scan.extract_stud")},
        {QStringLiteral("seedPointWorld"), QJsonArray{-30.0, 20.0, 26.0}},
        {QStringLiteral("radiusMm"), 22.0}
    };
    const auto refPlane = Workspace::ScanAnalyticQueryEngine::executeJson(refWs, planeReq);
    const auto refStud = Workspace::ScanAnalyticQueryEngine::executeJson(refWs, studReq);
    assert(refPlane.valid && refStud.valid);

    // Spawn child tubecad_worker.exe --mode=sandbox-rpc and attach shared memory across OS processes!
    QProcess worker;
    worker.start(findWorkerExePath(), {
        QStringLiteral("--mode=sandbox-rpc"),
        QStringLiteral("--shm-scan=%1").arg(QString::fromStdString(shmName))
    });
    assert(worker.waitForStarted(5000));

    const QJsonObject snapResp = sendRpcLine(worker, QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 1},
        {QStringLiteral("method"), QStringLiteral("workspace.capture_snapshot")},
        {QStringLiteral("params"), QJsonObject{{QStringLiteral("detailLevel"), QStringLiteral("Compact")}}}
    });
    assert(snapResp.value(QStringLiteral("result")).toObject()
               .value(QStringLiteral("globalAndScan")).toObject()
               .value(QStringLiteral("scanLoaded")).toBool() == true);

    const QJsonObject wPlaneResp = sendRpcLine(worker, QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 2},
        {QStringLiteral("method"), QStringLiteral("scan.query_analytic")},
        {QStringLiteral("params"), planeReq}
    });
    const QJsonObject wPlane = wPlaneResp.value(QStringLiteral("result")).toObject();
    assert(wPlane.value(QStringLiteral("valid")).toBool());
    const QJsonArray wOrigin = wPlane.value(QStringLiteral("originOrPointMm")).toArray();
    assert(std::abs(wOrigin[2].toDouble() - refPlane.originOrPointMm.z()) <= 1e-6);

    const QJsonObject wStudResp = sendRpcLine(worker, QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 3},
        {QStringLiteral("method"), QStringLiteral("scan.query_analytic")},
        {QStringLiteral("params"), studReq}
    });
    const QJsonObject wStud = wStudResp.value(QStringLiteral("result")).toObject();
    assert(wStud.value(QStringLiteral("valid")).toBool());
    assert(std::abs(wStud.value(QStringLiteral("radiusMm")).toDouble() - refStud.radiusMm) <= 1e-6);
    assert(wStud.value(QStringLiteral("suggestedThread")).toString() == refStud.suggestedThread);

    sendRpcLine(worker, QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 99},
        {QStringLiteral("method"), QStringLiteral("sandbox.shutdown")}
    });
    assert(worker.waitForFinished(5000));
    assert(worker.exitStatus() == QProcess::NormalExit && worker.exitCode() == 0);

    std::cout << "[Suite C] PASS\n";
}

// ============================================================================
// Suite D: VerifierLoop (R_total = -10.0 & 5 DFM Oracles) + sandbox-rpc & replay-trace E2E
// ============================================================================
void runSuiteD_VerifierAndWorkerModes()
{
    std::cout << "[Suite D] VerifierLoop (R_total & 5 DFM Oracles) + sandbox-rpc & replay-trace...\n";
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    // D1. Broken / open shell shape MUST score exactly R_total = -10.0
    {
        Handle(Geom_Plane) pln = new Geom_Plane(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1));
        TopoDS_Face openFace = BRepBuilderAPI_MakeFace(pln, 0.0, 50.0, 0.0, 50.0, 1e-6).Face();
        const auto badRep = Workspace::VerifierLoop::evaluateRawShape(openFace);
        assert(!badRep.geometryValid && !badRep.pha1Passed);
        assert(badRep.danglingEdgeLengthMm > 100.0);
        assert(std::abs(badRep.rewardTotal - (-10.0)) <= 1e-9);

        // Self-intersecting compound of two overlapping solids -> SIR > 0% -> R_total = -10.0
        TopoDS_Shape boxA = BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 0), gp_Pnt(40, 40, 40)).Shape();
        TopoDS_Shape boxB = BRepPrimAPI_MakeBox(gp_Pnt(20, 20, 20), gp_Pnt(60, 60, 60)).Shape();
        TopoDS_Compound selfInterComp;
        BRep_Builder builder;
        builder.MakeCompound(selfInterComp);
        builder.Add(selfInterComp, boxA);
        builder.Add(selfInterComp, boxB);
        const auto siRep = Workspace::VerifierLoop::evaluateRawShape(selfInterComp);
        assert(!siRep.geometryValid);
        assert(siRep.selfIntersectionRatioPct > 0.0);
        assert(std::abs(siRep.rewardTotal - (-10.0)) <= 1e-9);
    }

    // D2. All 5 Shop-Floor DFM Oracles rank DFM-violating < DFM-clean!
    // Oracle 1: BentTubeValidator (Min Clamp violation 40 < 75 mm vs clean 100 >= 75 mm)
    {
        Workspace::CadWorkspaceDocument wsBad, wsGood;
        TubeCore::BentTubeSpec badSpec;
        badSpec.name = QStringLiteral("BadBent");
        badSpec.outerDiameterMm = 48.3; badSpec.wallThicknessMm = 3.0;
        badSpec.clrMm = 145.0; badSpec.minClampLengthMm = 75.0;
        badSpec.piPoints = {{0, 0, 0}, {180, 0, 0}, {180, 350, 0}}; // Start straight = 180 - 145 = 35 mm < 75 mm!
        wsBad.tubeAssembly().addBentTube(badSpec);

        TubeCore::BentTubeSpec goodSpec = badSpec;
        goodSpec.name = QStringLiteral("GoodBent");
        goodSpec.piPoints = {{0, 0, 0}, {260, 0, 0}, {260, 350, 0}}; // Both legs >= 115 mm >= 75 mm!
        wsGood.tubeAssembly().addBentTube(goodSpec);

        const auto repBad = Workspace::VerifierLoop::evaluateWorkspace(wsBad);
        const auto repGood = Workspace::VerifierLoop::evaluateWorkspace(wsGood);
        assert(repBad.bentTubeViolationCount > 0 && !repBad.dfmAllClear);
        assert(repGood.bentTubeViolationCount == 0 && repGood.dfmAllClear);
        assert(repBad.rewardTotal < repGood.rewardTotal);
    }

    // Oracle 2 & 4b: TubeNotchEngine Laser ID (unnotched clashing T-joint vs ID-notched T-joint + TIG 24-pt)
    {
        Workspace::CadWorkspaceDocument wsUnnotched, wsNotched, wsTigBlocked;
        auto addTJoint = [](TubeCore::TubeFrameAssembly& asmRef) {
            TubeCore::CutWeldMemberSpec hdr;
            hdr.name = QStringLiteral("Header"); hdr.role = TubeCore::TubeRole::MainHoop;
            hdr.startPoint = {-200, 0, 0}; hdr.endPoint = {200, 0, 0};
            hdr.outerDiameterMm = 48.3; hdr.wallThicknessMm = 3.0;
            const int hId = asmRef.addCutWeldMember(hdr);

            TubeCore::CutWeldMemberSpec br;
            br.name = QStringLiteral("Branch"); br.role = TubeCore::TubeRole::CrossBar;
            br.startPoint = {0, 0, 0}; br.endPoint = {0, 220, 0};
            br.outerDiameterMm = 38.0; br.wallThicknessMm = 2.5;
            const int bId = asmRef.addCutWeldMember(br);
            return std::make_pair(hId, bId);
        };
        addTJoint(wsUnnotched.tubeAssembly());
        const auto [hId, bId] = addTJoint(wsNotched.tubeAssembly());
        TubeCore::NotchRequest nreq;
        nreq.headerId = hId; nreq.branchId = bId;
        nreq.type = TubeCore::NotchType::Cope;
        nreq.wallMode = TubeCore::LaserWallMode::InnerDiameter;
        const auto nres = TubeCore::TubeNotchEngine::applyNotch(wsNotched.tubeAssembly(), nreq);
        assert(nres.success && nres.minInnerWallPenetrationMm <= 1e-4);
        wsNotched.tubeAssembly().setNotchedShape(bId, nres.notchedShape);

        // TIG blocked case: same notched T-joint, plus a thick solid wall hugging the weld seam!
        const auto [hId2, bId2] = addTJoint(wsTigBlocked.tubeAssembly());
        wsTigBlocked.tubeAssembly().setNotchedShape(bId2, nres.notchedShape);
        auto* blkSk = wsTigBlocked.partDocument().addSketch(Geometry::Plane(Geometry::Point3(0, 0, 22), Geometry::Vector3::unitZ()));
        auto* p0 = blkSk->addPoint(-60, -10); auto* p1 = blkSk->addPoint(60, -10);
        auto* p2 = blkSk->addPoint(60, 80);   auto* p3 = blkSk->addPoint(-60, 80);
        blkSk->addLine(p0, p1); blkSk->addLine(p1, p2); blkSk->addLine(p2, p3); blkSk->addLine(p3, p0);
        auto blkExt = std::make_unique<Model::ExtrudeFeature>(wsTigBlocked.partDocument().nextObjectId());
        blkExt->setSketch(blkSk); blkExt->setDepth(60.0);
        wsTigBlocked.partDocument().addFeature(std::move(blkExt));
        wsTigBlocked.partDocument().recompute();

        const auto repUnnotched = Workspace::VerifierLoop::evaluateWorkspace(wsUnnotched);
        const auto repNotched = Workspace::VerifierLoop::evaluateWorkspace(wsNotched);
        const auto repTigBlocked = Workspace::VerifierLoop::evaluateWorkspace(wsTigBlocked);
        assert(repUnnotched.unnotchedIntersectionCount > 0);
        assert(repNotched.unnotchedIntersectionCount == 0 && repNotched.dfmAllClear);
        assert(repTigBlocked.tigBlockedJunctionCount > 0);
        assert(repUnnotched.rewardTotal < repNotched.rewardTotal);
        assert(repTigBlocked.rewardTotal < repNotched.rewardTotal);
    }

    // Oracle 3: StlCollisionClearanceMap (colliding tube at z = 12 vs clear tube at z = 95)
    {
        auto rawMesh = buildSyntheticMultiFeatureScanMesh(); // Flange at z = 15 mm
        auto bvh = Scan::ScanBvh::build(rawMesh);
        Workspace::CadWorkspaceDocument wsCollide, wsClear;
        wsCollide.setRawScanResources(rawMesh, bvh);
        wsClear.setRawScanResources(rawMesh, bvh);

        TubeCore::CutWeldMemberSpec tBad;
        tBad.name = QStringLiteral("CollidingTube");
        tBad.startPoint = {-40, 0, 12}; tBad.endPoint = {40, 0, 12}; // R=19 cuts right through z=15 scan!
        tBad.outerDiameterMm = 38.0; tBad.wallThicknessMm = 2.5;
        wsCollide.tubeAssembly().addCutWeldMember(tBad);

        TubeCore::CutWeldMemberSpec tGood = tBad;
        tGood.name = QStringLiteral("ClearTube");
        tGood.startPoint = {-40, 0, 95}; tGood.endPoint = {40, 0, 95};
        wsClear.tubeAssembly().addCutWeldMember(tGood);

        const auto repCol = Workspace::VerifierLoop::evaluateWorkspace(wsCollide);
        const auto repClr = Workspace::VerifierLoop::evaluateWorkspace(wsClear);
        assert(repCol.stlCollisionCount > 0 && repCol.rewardTotal < repClr.rewardTotal);
        assert(repClr.stlCollisionCount == 0);
    }

    // Oracle 4a & 5: VirtualWrenchClearanceChecker DIN 3124 + FlatPlateDxfExporter
    {
        Workspace::CadWorkspaceDocument wsBracket;
        auto* baseExt = buildParametricLBracket(wsBracket.partDocument(), 50.0);

        // Candidate 1: M10 hole too close to x=12 vertical wall (center at x = 19 -> wall gap 7 mm < DIN 3124 R=11.15 mm!)
        Model::CadTransaction txWrenchBad;
        Model::ParamBag bBad;
        bBad.setObjectRef(QStringLiteral("targetBodyId"), baseExt->id());
        bBad.setEnum(QStringLiteral("boltSize"), QStringLiteral("M10"), 3);
        bBad.setEnum(QStringLiteral("holeType"), QStringLiteral("Simple"), 0);
        bBad.setBool(QStringLiteral("throughAll"), true);
        bBad.setVec3List(QStringLiteral("entryPointsWorld"), {Eigen::Vector3d(19.0, 12.0, 25.0)});
        bBad.setVec3(QStringLiteral("holeAxis"), Eigen::Vector3d(0.0, -1.0, 0.0));
        txWrenchBad.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.hole_wizard"), QStringLiteral("HoleTight"), bBad});

        // Candidate 2: M10 hole with ample DIN 3124 wrench clearance (center at x = 55 -> 43 mm from wall!)
        Model::CadTransaction txWrenchGood;
        Model::ParamBag bGood = bBad;
        bGood.setVec3List(QStringLiteral("entryPointsWorld"), {Eigen::Vector3d(55.0, 12.0, 25.0)});
        txWrenchGood.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.hole_wizard"), QStringLiteral("HoleClear"), bGood});

        const auto repWBad = Workspace::VerifierLoop::verifyCandidateTransaction(wsBracket, txWrenchBad);
        const auto repWGood = Workspace::VerifierLoop::verifyCandidateTransaction(wsBracket, txWrenchGood);
        assert(repWBad.wrenchCollisionCount > 0);
        assert(repWGood.wrenchCollisionCount == 0 && repWGood.dfmAllClear);
        assert(repWBad.rewardTotal < repWGood.rewardTotal);

        // Oracle 5: FlatPlateDxfExporter check (3D cross-drilled L-bracket fails 2D laser flat-plate check vs uniform 6mm flat plate passes!)
        Workspace::VerifyOptions plateOpts;
        plateOpts.expectFlatPlate = true;
        const auto repNotPlate = Workspace::VerifierLoop::verifyCandidateTransaction(wsBracket, txWrenchGood, plateOpts);
        assert(!repNotPlate.flatPlateValid);

        Workspace::CadWorkspaceDocument wsFlat;
        auto* fsk = wsFlat.partDocument().addSketch(Geometry::Plane::XY());
        auto* q0 = fsk->addPoint(0, 0); auto* q1 = fsk->addPoint(100, 0);
        auto* q2 = fsk->addPoint(100, 60); auto* q3 = fsk->addPoint(0, 60);
        auto* fl0 = fsk->addLine(q0, q1); auto* fl1 = fsk->addLine(q1, q2);
        auto* fl2 = fsk->addLine(q2, q3); auto* fl3 = fsk->addLine(q3, q0);
        fsk->addFixedConstraint(q0->id());
        fsk->addHorizontalConstraint(fl0->id()); fsk->addVerticalConstraint(fl1->id());
        fsk->addHorizontalConstraint(fl2->id()); fsk->addVerticalConstraint(fl3->id());
        fsk->addDistanceConstraint(q0->id(), q1->id(), 100.0);
        fsk->addDistanceConstraint(q1->id(), q2->id(), 60.0);
        fsk->solve();
        auto fext = std::make_unique<Model::ExtrudeFeature>(wsFlat.partDocument().nextObjectId());
        fext->setSketch(fsk); fext->setDepth(6.0);
        wsFlat.partDocument().addFeature(std::move(fext));
        wsFlat.partDocument().recompute();
        const auto repFlat = Workspace::VerifierLoop::evaluateWorkspace(wsFlat, plateOpts);
        assert(repFlat.flatPlateValid && repFlat.rewardTotal > repNotPlate.rewardTotal);
    }

    // D3. End-to-End tubecad_worker --mode=sandbox-rpc (MCP + all 4 primitives + GhostPreview + CommitUndoable)
    {
        const QString projPath = QDir(tmpDir.path()).filePath(QStringLiteral("sandbox_base.tcproj"));
        Workspace::CadWorkspaceDocument baseWs;
        auto* baseExt = buildParametricLBracket(baseWs.partDocument(), 40.0);
        const double vBefore = solidVolumeMm3(baseWs.partDocument().shape());
        assert(baseWs.saveToFile(projPath));

        QProcess worker;
        worker.start(findWorkerExePath(), {
            QStringLiteral("--mode=sandbox-rpc"),
            QStringLiteral("--project=%1").arg(projPath)
        });
        assert(worker.waitForStarted(5000));

        // MCP initialize & tools/list
        const auto initResp = sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), 1},
            {QStringLiteral("method"), QStringLiteral("initialize")}
        });
        assert(initResp.value(QStringLiteral("result")).toObject().contains(QStringLiteral("serverInfo")));

        const auto toolsResp = sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), 2},
            {QStringLiteral("method"), QStringLiteral("tools/list")}
        });
        assert(toolsResp.value(QStringLiteral("result")).toObject()
                   .value(QStringLiteral("tools")).toArray().size() >= 4);

        // 1. workspace.capture_snapshot -> find a convex vertical 40mm edge handle "B1.E*"
        const auto snapResp = sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), 3},
            {QStringLiteral("method"), QStringLiteral("workspace.capture_snapshot")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("detailLevel"), QStringLiteral("Standard")}}}
        });
        const QJsonArray edgesJson = snapResp.value(QStringLiteral("result")).toObject()
            .value(QStringLiteral("brepWingedGraph")).toObject()
            .value(QStringLiteral("B1")).toObject()
            .value(QStringLiteral("edges")).toArray();
        QString targetEdgeHandle;
        for (const QJsonValue& ev : edgesJson) {
            const QJsonObject eo = ev.toObject();
            if (eo.value(QStringLiteral("convexity")).toString() == QLatin1String("Convex") &&
                std::abs(eo.value(QStringLiteral("lenMm")).toDouble() - 40.0) <= 0.5) {
                targetEdgeHandle = eo.value(QStringLiteral("id")).toString();
                break;
            }
        }
        assert(!targetEdgeHandle.isEmpty());

        const QJsonObject chamferTxJson{
            {QStringLiteral("txId"), QStringLiteral("rpc-chamfer-1")},
            {QStringLiteral("actor"), QStringLiteral("AiCoPilot")},
            {QStringLiteral("ops"), QJsonArray{
                QJsonObject{
                    {QStringLiteral("op"), QStringLiteral("CreateFeatureOp")},
                    {QStringLiteral("featureId"), -1},
                    {QStringLiteral("typeId"), QStringLiteral("solid.chamfer")},
                    {QStringLiteral("name"), QStringLiteral("AiChamfer")},
                    {QStringLiteral("params"), QJsonObject{
                        {QStringLiteral("baseFeatureId"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("ObjectIdRef")}, {QStringLiteral("val"), baseExt->id()}}},
                        {QStringLiteral("distanceMm"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("LengthMm")}, {QStringLiteral("val"), 3.0}}},
                        {QStringLiteral("tangentPropagation"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("Boolean")}, {QStringLiteral("val"), false}}},
                        {QStringLiteral("chamferAllEdges"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("Boolean")}, {QStringLiteral("val"), false}}},
                        {QStringLiteral("edgeRefs"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("TopoRefList")}, {QStringLiteral("val"), QJsonArray{targetEdgeHandle}}}}
                    }}
                }
            }}
        };

        // 2. sandbox.verify_candidate
        const auto verResp = sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), 4},
            {QStringLiteral("method"), QStringLiteral("sandbox.verify_candidate")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("transaction"), chamferTxJson}}}
        });
        assert(verResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("pha1Passed")).toBool());
        assert(verResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("rewardTotal")).toDouble() > 5.0);

        // 3. workspace.stage_or_commit (GhostPreview must NOT mutate committed workspace!)
        const auto ghostResp = sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), 5},
            {QStringLiteral("method"), QStringLiteral("workspace.stage_or_commit")},
            {QStringLiteral("params"), QJsonObject{
                {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")},
                {QStringLiteral("transaction"), chamferTxJson}
            }}
        });
        assert(ghostResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("staged")).toBool());
        assert(!ghostResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool());

        // 4. workspace.stage_or_commit (CommitUndoable -> 3x3 right-triangle prism of length 40 removed = 0.5*3*3*40 = 180 mm^3!)
        const auto commitResp = sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), 6},
            {QStringLiteral("method"), QStringLiteral("workspace.stage_or_commit")},
            {QStringLiteral("params"), QJsonObject{
                {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
                {QStringLiteral("transaction"), chamferTxJson}
            }}
        });
        const QJsonObject commitRes = commitResp.value(QStringLiteral("result")).toObject();
        assert(commitRes.value(QStringLiteral("committed")).toBool());
        const double vAfterRpc = commitRes.value(QStringLiteral("verifyReport")).toObject()
            .value(QStringLiteral("totalVolumeMm3")).toDouble();
        assert(std::abs((vBefore - 180.0) - vAfterRpc) <= 1e-2);

        sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), 7},
            {QStringLiteral("method"), QStringLiteral("sandbox.shutdown")}
        });
        assert(worker.waitForFinished(5000));
        assert(worker.exitStatus() == QProcess::NormalExit && worker.exitCode() == 0);
    }

    // D4. Track B1 Deterministic FlightRecorder Trace Replay (tubecad_worker --mode=replay-trace)
    {
        const QString tracePath = QDir(tmpDir.path()).filePath(QStringLiteral("golden_session.tctrace.jsonl"));
        const QString replayDir = QDir(tmpDir.path()).filePath(QStringLiteral("replay_out"));
        double expectedFinalVol = 0.0;

        {
            Workspace::FlightRecorder recorder(tracePath, true);
            Workspace::CadWorkspaceDocument ws;
            auto* sk = ws.partDocument().addSketch(Geometry::Plane::XY());
            auto* p0 = sk->addPoint(0, 0); auto* p1 = sk->addPoint(60, 0);
            auto* p2 = sk->addPoint(60, 40); auto* p3 = sk->addPoint(0, 40);
            auto* l0 = sk->addLine(p0, p1); auto* l1 = sk->addLine(p1, p2);
            auto* l2 = sk->addLine(p2, p3); auto* l3 = sk->addLine(p3, p0);
            sk->addFixedConstraint(p0->id());
            sk->addHorizontalConstraint(l0->id()); sk->addVerticalConstraint(l1->id());
            sk->addHorizontalConstraint(l2->id()); sk->addVerticalConstraint(l3->id());
            sk->addDistanceConstraint(p0->id(), p1->id(), 60.0);
            sk->addDistanceConstraint(p1->id(), p2->id(), 40.0);
            sk->solve();

            recorder.recordWorkspaceBaseline(
                ws.serializeToJson(Workspace::CadWorkspaceDocument::kSchemaVersionV3),
                Model::CadTransactionExecutor::computeDocumentStateHash(ws.partDocument()));
            ws.setFlightRecorder(&recorder);

            // Commit 1: Extrude 20 mm (rejected -> undone)
            Model::CadTransaction txBad;
            txBad.txId = QStringLiteral("trace-tx-1");
            Model::ParamBag b1;
            b1.setObjectRef(QStringLiteral("sketchId"), sk->id());
            b1.setLength(QStringLiteral("depthMm"), 20.0);
            txBad.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.extrude"), QStringLiteral("Plate"), b1});
            Model::ExecutedCadTransaction exec1;
            assert(ws.executeTransaction(txBad, &exec1));
            assert(ws.undoExecutedTransaction(exec1));

            // Commit 2: Extrude 15 mm (chosen -> triggers DPO pair!)
            Model::CadTransaction txGood;
            txGood.txId = QStringLiteral("trace-tx-2");
            Model::ParamBag b2;
            b2.setObjectRef(QStringLiteral("sketchId"), sk->id());
            b2.setLength(QStringLiteral("depthMm"), 15.0);
            txGood.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.extrude"), QStringLiteral("Plate"), b2});
            Model::ExecutedCadTransaction exec2;
            assert(ws.executeTransaction(txGood, &exec2));

            recorder.recordShopVerifiedMilestone(
                Model::CadTransactionExecutor::computeDocumentStateHash(ws.partDocument()),
                QStringLiteral("STEP"));
            recorder.flush();
            expectedFinalVol = solidVolumeMm3(ws.partDocument().shape());
            ws.setFlightRecorder(nullptr);
        }

        QProcess replayProc;
        replayProc.start(findWorkerExePath(), {
            QStringLiteral("--mode=replay-trace"),
            QStringLiteral("--input=%1").arg(tracePath),
            QStringLiteral("--output=%1").arg(replayDir)
        });
        assert(replayProc.waitForFinished(15000));
        assert(replayProc.exitStatus() == QProcess::NormalExit && replayProc.exitCode() == 0);

        const QString reportJsonPath = QDir(replayDir).filePath(QStringLiteral("replay_report.json"));
        assert(QFileInfo::exists(reportJsonPath));
        QFile rf(reportJsonPath);
        assert(rf.open(QIODevice::ReadOnly));
        const QJsonObject repObj = QJsonDocument::fromJson(rf.readAll()).object();
        assert(repObj.value(QStringLiteral("success")).toBool());
        assert(repObj.value(QStringLiteral("hashMismatches")).toInt(-1) == 0);
        assert(repObj.value(QStringLiteral("dpoPairsObserved")).toInt(0) >= 1);
        assert(std::abs(repObj.value(QStringLiteral("finalVolumeMm3")).toDouble() - expectedFinalVol) <= 1e-3);
        assert(!repObj.value(QStringLiteral("orthoPngPaths")).toArray().isEmpty());
        assert(!repObj.value(QStringLiteral("hlrSvgPaths")).toArray().isEmpty());
        assert(!repObj.value(QStringLiteral("brepJsonPaths")).toArray().isEmpty());
        for (const QJsonValue& p : repObj.value(QStringLiteral("orthoPngPaths")).toArray()) {
            assert(QFileInfo::exists(p.toString()) && QFileInfo(p.toString()).size() > 512);
        }
        for (const QJsonValue& p : repObj.value(QStringLiteral("hlrSvgPaths")).toArray()) {
            assert(QFileInfo::exists(p.toString()) && QFileInfo(p.toString()).size() > 256);
        }
        for (const QJsonValue& p : repObj.value(QStringLiteral("brepJsonPaths")).toArray()) {
            assert(QFileInfo::exists(p.toString()) && QFileInfo(p.toString()).size() > 128);
        }
    }

    std::cout << "[Suite D] PASS\n";
}

// ============================================================================
// Suite E: Adversarial Edge Cases, Empty Inputs, OS PAGE_READONLY & Error Paths
// ============================================================================
void runSuiteE_AdversarialEdgeCasesAndErrorPaths()
{
    std::cout << "[Suite E] Empty inputs, SolveSpace conflicts, OS PAGE_READONLY & RPC/Trace error paths...\n";
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    // E1. Empty workspace & null shape across all Stage 3 sensors and VerifierLoop
    {
        Workspace::CadWorkspaceDocument emptyWs;
        const auto emptyTopo = Workspace::BRepTopologyExtractor::extract(emptyWs);
        assert(emptyTopo.entities.empty());
        assert(emptyTopo.toJson().isEmpty());

        const auto emptySnap = Workspace::CadContextSnapshotBuilder::capture(emptyWs);
        assert(emptySnap.globalAndScan.value(QStringLiteral("scanLoaded")).toBool() == false);
        assert(emptySnap.brepWingedGraph.isEmpty());

        const QString emptyPng = QDir(tmpDir.path()).filePath(QStringLiteral("empty_ortho.png"));
        const auto emptyOrtho = Workspace::CpuOrthoIdShader::renderQuadSheet(emptyWs, emptyPng);
        assert(emptyOrtho.success && emptyOrtho.placedLabels.empty());
        QImage qEmpty;
        assert(qEmpty.loadFromData(emptyOrtho.pngBytes, "PNG"));
        assert(qEmpty.width() == 1024 && qEmpty.height() == 1024);

        const QString emptySvg = QDir(tmpDir.path()).filePath(QStringLiteral("empty_hlr.svg"));
        const auto emptyHlr = Workspace::HlrSvgExporter::exportQuadSheetSvg(emptyWs, emptySvg);
        assert(emptyHlr.success && emptyHlr.visibleSegmentCount == 0 && emptyHlr.hiddenSegmentCount == 0);

        const auto noScanQuery = Workspace::ScanAnalyticQueryEngine::executeJson(emptyWs, QJsonObject{
            {QStringLiteral("queryType"), QStringLiteral("scan.fit_plane")},
            {QStringLiteral("seedPointWorld"), QJsonArray{0.0, 0.0, 0.0}}
        });
        assert(!noScanQuery.valid && noScanQuery.errorCode == QLatin1String("ERR_NO_SCAN_LOADED"));

        const auto emptyVer = Workspace::VerifierLoop::evaluateWorkspace(emptyWs);
        assert(!emptyVer.pha1Passed && !emptyVer.geometryValid);
        assert(std::abs(emptyVer.rewardTotal - 0.0) <= 1e-9);

        const auto nullShapeVer = Workspace::VerifierLoop::evaluateRawShape(TopoDS_Shape());
        assert(!nullShapeVer.pha1Passed && !nullShapeVer.geometryValid);
        assert(std::abs(nullShapeVer.rewardTotal - (-10.0)) <= 1e-9);
    }

    // E2. SolveSpace conflicting sketch constraints + impossible candidate transaction
    {
        Workspace::CadWorkspaceDocument wsConflict;
        auto* baseExt = buildParametricLBracket(wsConflict.partDocument(), 30.0);
        const double vClean = solidVolumeMm3(wsConflict.partDocument().shape());
        const auto repClean = Workspace::VerifierLoop::evaluateWorkspace(wsConflict);
        assert(repClean.pha1Passed && repClean.solveSpaceConflictCount == 0);

        // Add a second sketch with contradictory distance constraints (50 mm vs 90 mm on same segment)
        auto* badSk = wsConflict.partDocument().addSketch(Geometry::Plane::XY());
        auto* a = badSk->addPoint(0.0, 0.0);
        auto* b = badSk->addPoint(50.0, 0.0);
        badSk->addLine(a, b);
        badSk->addFixedConstraint(a->id());
        badSk->addDistanceConstraint(a->id(), b->id(), 50.0);
        badSk->addDistanceConstraint(a->id(), b->id(), 90.0);
        badSk->solve();
        assert(!badSk->conflictingConstraintIds().empty());

        const auto repConflict = Workspace::VerifierLoop::evaluateWorkspace(wsConflict);
        assert(!repConflict.pha1Passed);
        assert(repConflict.solveSpaceConflictCount >= 1);
        assert(!repConflict.solveSpaceConflictIds.empty());
        assert(repConflict.rewardTotal < repClean.rewardTotal);

        const auto snapConflict = Workspace::CadContextSnapshotBuilder::capture(wsConflict);
        bool sawConflictDiag = false;
        for (const QJsonValue& dv : snapConflict.structuredDiagnostics) {
            if (dv.toObject().value(QStringLiteral("code")).toString() == QLatin1String("ERR_SOLVESPACE_CONFLICT")) {
                sawConflictDiag = true;
            }
        }
        assert(sawConflictDiag);

        // Impossible Fillet radius (500 mm on 12 mm wall) in verifyCandidateTransaction -> -10.0 without mutating baseline!
        const auto topo = Workspace::BRepTopologyExtractor::extract(wsConflict);
        const QString firstEdge = topo.findEntity(QStringLiteral("B1"))->edges.front().id;
        Model::CadTransaction impossibleTx;
        impossibleTx.txId = QStringLiteral("tx-impossible-fillet");
        Model::ParamBag ib;
        ib.setObjectRef(QStringLiteral("baseFeatureId"), baseExt->id());
        ib.setLength(QStringLiteral("radiusMm"), 500.0);
        ib.set(QStringLiteral("edgeRefs"), Model::ParamValue::fromTopoHandleList({firstEdge}));
        impossibleTx.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.fillet"), QStringLiteral("HugeFillet"), ib});

        const auto repImpossible = Workspace::VerifierLoop::verifyCandidateTransaction(wsConflict, impossibleTx);
        assert(!repImpossible.pha1Passed && std::abs(repImpossible.rewardTotal - (-10.0)) <= 1e-9);
        assert(std::abs(solidVolumeMm3(wsConflict.partDocument().shape()) - vClean) <= 1e-6);
    }

    // E3. OS Hardware Read-Only Page Protection (PAGE_READONLY) & invalid Shared Memory inputs
    {
        auto rawMesh = buildSyntheticMultiFeatureScanMesh();
        auto bvh = Scan::ScanBvh::build(rawMesh);
        std::string err;
        assert(Scan::ScanSharedMemoryPublisher::publish("", *rawMesh, *bvh, &err) == nullptr);
        assert(!Scan::ScanSharedMemoryClient::attachReadOnly("").valid);
        assert(!Scan::ScanSharedMemoryClient::attachReadOnly("NonExistent_TubeCAD_Shm_EdgeCase").valid);

        const std::string shmName = "TubeCAD_Stage3_RO_" + QUuid::createUuid().toString(QUuid::Id128).toStdString();
        auto pub = Scan::ScanSharedMemoryPublisher::publish(shmName, *rawMesh, *bvh, &err);
        assert(pub != nullptr);
        const auto att = Scan::ScanSharedMemoryClient::attachReadOnly(shmName);
        assert(att.valid && att.mesh && att.bvh);
#ifdef _WIN32
        MEMORY_BASIC_INFORMATION mbi{};
        assert(VirtualQuery(att.mesh->vertexData(), &mbi, sizeof(mbi)) == sizeof(mbi));
        assert(mbi.Protect == PAGE_READONLY);
        MEMORY_BASIC_INFORMATION mbiBvh{};
        assert(VirtualQuery(att.bvh->nodesData(), &mbiBvh, sizeof(mbiBvh)) == sizeof(mbiBvh));
        assert(mbiBvh.Protect == PAGE_READONLY);
#endif
    }

    // E4. Malformed JSON-RPC, Unknown Method, MCP tools/call & Tampered/Corrupt Trace Replay
    {
        QProcess worker;
        worker.start(findWorkerExePath(), {QStringLiteral("--mode=sandbox-rpc")});
        assert(worker.waitForStarted(5000));

        // 1. Malformed JSON line -> -32700 Parse Error, worker stays alive!
        assert(worker.write("{corrupt_json_line\n") > 0);
        worker.waitForBytesWritten(2000);
        while (!worker.canReadLine()) assert(worker.waitForReadyRead(5000));
        const QJsonObject parseErrResp = QJsonDocument::fromJson(worker.readLine().trimmed()).object();
        assert(parseErrResp.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt() == -32700);

        // 2. Unknown RPC method -> -32601 Method Not Found, worker stays alive!
        const QJsonObject notFoundResp = sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 404},
            {QStringLiteral("method"), QStringLiteral("nonexistent.rpc_method")}
        });
        assert(notFoundResp.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt() == -32601);

        // 3. MCP tools/call envelope -> valid structuredContent!
        const QJsonObject mcpCallResp = sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 405},
            {QStringLiteral("method"), QStringLiteral("tools/call")},
            {QStringLiteral("params"), QJsonObject{
                {QStringLiteral("name"), QStringLiteral("workspace.capture_snapshot")},
                {QStringLiteral("arguments"), QJsonObject{{QStringLiteral("detailLevel"), QStringLiteral("Compact")}}}
            }}
        });
        assert(mcpCallResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool() == false);
        assert(mcpCallResp.value(QStringLiteral("result")).toObject()
                   .value(QStringLiteral("structuredContent")).toObject()
                   .value(QStringLiteral("schemaVersion")).toString() == QLatin1String("cad_context_snapshot.v1"));

        sendRpcLine(worker, QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 406},
            {QStringLiteral("method"), QStringLiteral("sandbox.shutdown")}
        });
        assert(worker.waitForFinished(5000) && worker.exitCode() == 0);

        // 4. Corrupt JSONL trace in --mode=replay-trace -> non-zero exit code cleanly!
        const QString badTracePath = QDir(tmpDir.path()).filePath(QStringLiteral("corrupt.tctrace.jsonl"));
        {
            QFile bf(badTracePath);
            assert(bf.open(QIODevice::WriteOnly | QIODevice::Truncate));
            bf.write("{broken jsonl line\n");
        }
        QProcess badReplay;
        badReplay.start(findWorkerExePath(), {
            QStringLiteral("--mode=replay-trace"),
            QStringLiteral("--input=%1").arg(badTracePath),
            QStringLiteral("--output=%1").arg(QDir(tmpDir.path()).filePath(QStringLiteral("bad_replay_out")))
        });
        assert(badReplay.waitForFinished(5000));
        assert(badReplay.exitStatus() == QProcess::NormalExit && badReplay.exitCode() != 0);

        // 5. Tampered stateHash in --mode=replay-trace -> detects hashMismatches > 0 & exits non-zero!
        const QString tamperedPath = QDir(tmpDir.path()).filePath(QStringLiteral("tampered.tctrace.jsonl"));
        {
            Workspace::FlightRecorder rec(tamperedPath, true);
            Workspace::CadWorkspaceDocument ws;
            rec.recordWorkspaceBaseline(ws.serializeToJson(Workspace::CadWorkspaceDocument::kSchemaVersionV3),
                                        QStringLiteral("DEADBEEF00000000")); // Tampered baseline hash!
            rec.flush();
        }
        const QString tampOut = QDir(tmpDir.path()).filePath(QStringLiteral("tampered_out"));
        QProcess tampReplay;
        tampReplay.start(findWorkerExePath(), {
            QStringLiteral("--mode=replay-trace"),
            QStringLiteral("--input=%1").arg(tamperedPath),
            QStringLiteral("--output=%1").arg(tampOut)
        });
        assert(tampReplay.waitForFinished(5000));
        assert(tampReplay.exitStatus() == QProcess::NormalExit && tampReplay.exitCode() != 0);
        QFile trf(QDir(tampOut).filePath(QStringLiteral("replay_report.json")));
        assert(trf.open(QIODevice::ReadOnly));
        const QJsonObject trObj = QJsonDocument::fromJson(trf.readAll()).object();
        assert(!trObj.value(QStringLiteral("success")).toBool());
        assert(trObj.value(QStringLiteral("hashMismatches")).toInt(0) == 1);
    }

    std::cout << "[Suite E] PASS\n";
}

// ============================================================================
// Suite F: Reviewer Adversarial Regressions (Laser OD vs ID, Multi-Op SplitBody,
//          Windows MCP Binary Content-Length, Thin-Plate Occlusion, Rotated/Scaled Scan)
// ============================================================================
void runSuiteF_ReviewerAdversarialRegressions()
{
    std::cout << "[Suite F] Reviewer adversarial regressions (DFM Laser OD/ID, Multi-Op SplitBody, MCP framing, Thin-Plate Occlusion, Scaled/Rotated Scan)...\n";
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    // F1. VerifierLoop Oracle 2: Laser OuterDiameter (OD) saddle cut vs InnerDiameter (ID) 4-axis radial cut
    //     + 3-tube H-frame where Branch is notched ONLY at Header 1 while crashing unnotched through Header 2!
    {
        auto buildTJointWs = [](TubeCore::LaserWallMode wallMode, Workspace::CadWorkspaceDocument& outWs) {
            TubeCore::CutWeldMemberSpec hdr;
            hdr.name = QStringLiteral("Header");
            hdr.role = TubeCore::TubeRole::MainHoop;
            hdr.startPoint = {-200, 0, 0};
            hdr.endPoint = {200, 0, 0};
            hdr.outerDiameterMm = 48.3;
            hdr.wallThicknessMm = 3.0;
            const int hId = outWs.tubeAssembly().addCutWeldMember(hdr);

            TubeCore::CutWeldMemberSpec br;
            br.name = QStringLiteral("Branch");
            br.role = TubeCore::TubeRole::CrossBar;
            br.startPoint = {0, 0, 0};
            br.endPoint = {0, 220, 0};
            br.outerDiameterMm = 38.0;
            br.wallThicknessMm = 2.5;
            const int bId = outWs.tubeAssembly().addCutWeldMember(br);

            TubeCore::NotchRequest nreq;
            nreq.headerId = hId;
            nreq.branchId = bId;
            nreq.type = TubeCore::NotchType::Cope;
            nreq.wallMode = wallMode;
            const auto nres = TubeCore::TubeNotchEngine::applyNotch(outWs.tubeAssembly(), nreq);
            assert(nres.success);
            outWs.tubeAssembly().setNotchedShape(bId, nres.notchedShape);
        };

        Workspace::CadWorkspaceDocument wsId, wsOd;
        buildTJointWs(TubeCore::LaserWallMode::InnerDiameter, wsId);
        buildTJointWs(TubeCore::LaserWallMode::OuterDiameter, wsOd);

        const auto repId = Workspace::VerifierLoop::evaluateWorkspace(wsId);
        const auto repOd = Workspace::VerifierLoop::evaluateWorkspace(wsOd);
        assert(repId.maxLaserInnerPenetrationMm <= 0.02 && repId.dfmAllClear);
        assert(repOd.maxLaserInnerPenetrationMm > 0.5 && !repOd.dfmAllClear);
        assert(repOd.rewardTotal < repId.rewardTotal);

        // Dual-header partial notch: Branch notched against Header1 (y=0) ONLY, crashing unnotched through Header2 (y=220)
        Workspace::CadWorkspaceDocument wsPartial;
        TubeCore::CutWeldMemberSpec h1;
        h1.name = QStringLiteral("H1"); h1.role = TubeCore::TubeRole::MainHoop;
        h1.startPoint = {-200, 0, 0}; h1.endPoint = {200, 0, 0};
        h1.outerDiameterMm = 48.3; h1.wallThicknessMm = 3.0;
        const int h1Id = wsPartial.tubeAssembly().addCutWeldMember(h1);

        TubeCore::CutWeldMemberSpec h2 = h1;
        h2.name = QStringLiteral("H2");
        h2.startPoint = {-200, 220, 0}; h2.endPoint = {200, 220, 0};
        wsPartial.tubeAssembly().addCutWeldMember(h2);

        TubeCore::CutWeldMemberSpec br;
        br.name = QStringLiteral("CrossBrace"); br.role = TubeCore::TubeRole::CrossBar;
        br.startPoint = {0, 0, 0}; br.endPoint = {0, 220, 0};
        br.outerDiameterMm = 38.0; br.wallThicknessMm = 2.5;
        const int brId = wsPartial.tubeAssembly().addCutWeldMember(br);

        TubeCore::NotchRequest nreq1;
        nreq1.headerId = h1Id; nreq1.branchId = brId;
        nreq1.wallMode = TubeCore::LaserWallMode::InnerDiameter;
        const auto nr1 = TubeCore::TubeNotchEngine::applyNotch(wsPartial.tubeAssembly(), nreq1);
        assert(nr1.success);
        wsPartial.tubeAssembly().setNotchedShape(brId, nr1.notchedShape); // br.hasNotch == true, yet End 2 is unnotched!

        const auto repPartial = Workspace::VerifierLoop::evaluateWorkspace(wsPartial);
        assert(repPartial.unnotchedIntersectionCount >= 1);
        assert(!repPartial.dfmAllClear);
        assert(repPartial.rewardTotal < repId.rewardTotal);

        // Secondary brace (T3, CrossBar) notched with OD mode onto middle of an ALREADY-NOTCHED CrossBar (T2, hasNotch=true against T1):
        Workspace::CadWorkspaceDocument wsCageChain;
        TubeCore::CutWeldMemberSpec cMain;
        cMain.name = QStringLiteral("MainPost"); cMain.role = TubeCore::TubeRole::MainHoop;
        cMain.startPoint = {-200, 0, -150}; cMain.endPoint = {-200, 0, 150};
        cMain.outerDiameterMm = 48.3; cMain.wallThicknessMm = 3.0;
        const int cmId = wsCageChain.tubeAssembly().addCutWeldMember(cMain);

        TubeCore::CutWeldMemberSpec cBar;
        cBar.name = QStringLiteral("NotchedCrossBar"); cBar.role = TubeCore::TubeRole::CrossBar;
        cBar.startPoint = {-200, 0, 0}; cBar.endPoint = {200, 0, 0};
        cBar.outerDiameterMm = 48.3; cBar.wallThicknessMm = 3.0;
        const int cbId = wsCageChain.tubeAssembly().addCutWeldMember(cBar);

        TubeCore::NotchRequest nrBar;
        nrBar.headerId = cmId; nrBar.branchId = cbId; nrBar.wallMode = TubeCore::LaserWallMode::InnerDiameter;
        const auto resBar = TubeCore::TubeNotchEngine::applyNotch(wsCageChain.tubeAssembly(), nrBar);
        assert(resBar.success);
        wsCageChain.tubeAssembly().setNotchedShape(cbId, resBar.notchedShape); // cb.hasNotch == true!

        TubeCore::CutWeldMemberSpec cSub;
        cSub.name = QStringLiteral("SubBraceOd"); cSub.role = TubeCore::TubeRole::CrossBar; // Same role as cBar!
        cSub.startPoint = {0, 0, 0}; cSub.endPoint = {0, 220, 0};
        cSub.outerDiameterMm = 38.0; cSub.wallThicknessMm = 2.5;
        const int csId = wsCageChain.tubeAssembly().addCutWeldMember(cSub);

        TubeCore::NotchRequest nrSubOd;
        nrSubOd.headerId = cbId; nrSubOd.branchId = csId; nrSubOd.wallMode = TubeCore::LaserWallMode::OuterDiameter;
        const auto resSubOd = TubeCore::TubeNotchEngine::applyNotch(wsCageChain.tubeAssembly(), nrSubOd);
        assert(resSubOd.success);
        wsCageChain.tubeAssembly().setNotchedShape(csId, resSubOd.notchedShape);

        const auto repCageChain = Workspace::VerifierLoop::evaluateWorkspace(wsCageChain);
        assert(repCageChain.maxLaserInnerPenetrationMm > 0.5 && !repCageChain.dfmAllClear);
        assert(repCageChain.rewardTotal < repId.rewardTotal);
    }

    // F2. Multi-step CadTransaction (ops.size() == 2) with SplitBody ("B1" -> "B1" + "B2") & handle-only Chamfer on "B2.E*"!
    {
        Workspace::CadWorkspaceDocument wsSplit;
        auto* sk = wsSplit.partDocument().addSketch(Geometry::Plane::XY());
        auto* p0 = sk->addPoint(0, 0); auto* p1 = sk->addPoint(100, 0);
        auto* p2 = sk->addPoint(100, 40); auto* p3 = sk->addPoint(0, 40);
        sk->addLine(p0, p1); sk->addLine(p1, p2); sk->addLine(p2, p3); sk->addLine(p3, p0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(wsSplit.partDocument().nextObjectId());
        ext->setName(QStringLiteral("ClampBlock"));
        ext->setSketch(sk);
        ext->setDepth(20.0);
        wsSplit.partDocument().addFeature(std::move(ext));
        wsSplit.partDocument().recompute();
        const double volFull = 100.0 * 40.0 * 20.0;
        assert(std::abs(solidVolumeMm3(wsSplit.partDocument().shape()) - volFull) <= 1e-3);

        // Build a single 2-op JSON transaction where Op 0 splits "B1" at X = 50 with gap = 2.0 mm (so halves are [0,49] and [51,100]),
        // and Op 1 chamfers a vertical 20mm outer corner edge "B2.E*" on the second body WITHOUT pre-knowing integer feature IDs!
        QString b2EdgeHandle;
        {
            auto preview = wsSplit.forkForSinglePreview();
            auto sp = std::make_unique<Model::SplitBodyFeature>(preview->partDocument().nextObjectId());
            sp->setTargetBody(preview->partDocument().features().front());
            sp->setClampGapMm(2.0);
            sp->setSplitPlane(Geometry::Plane(Geometry::Point3(50.0, 0.0, 0.0), Geometry::Vector3::unitX()));
            preview->partDocument().addFeature(std::move(sp));
            preview->partDocument().recompute();
            const auto splitTopo = Workspace::BRepTopologyExtractor::extract(*preview);
            const auto* b2 = splitTopo.findEntity(QStringLiteral("B2"));
            assert(b2 != nullptr);
            for (const auto& f : b2->faces) {
                const auto ref = splitTopo.lookupTopoRef(f.id);
                assert(ref.has_value() && splitTopo.lookupHandle(*ref, *preview) == f.id);
            }
            for (const auto& e : b2->edges) {
                const auto ref = splitTopo.lookupTopoRef(e.id);
                assert(ref.has_value() && splitTopo.lookupHandle(*ref, *preview) == e.id);
                if (e.convexity == Model::DihedralConvexity::Convex &&
                    (std::abs(e.centroidMm.x() - 0.0) <= 0.5 || std::abs(e.centroidMm.x() - 100.0) <= 0.5) &&
                    std::abs(e.centroidMm.y() - 40.0) <= 0.5 &&
                    std::abs(e.lengthMm - 20.0) <= 0.5) {
                    b2EdgeHandle = e.id;
                }
            }
            assert(!b2EdgeHandle.isEmpty());
        }

        // Sub-millimeter thin-fin opposite-normal & tangent round-trip check (0.15 mm fin -> dCentroid = 0.15 mm < 2.0 mm):
        {
            Workspace::CadWorkspaceDocument wsFin;
            auto* skFin = wsFin.partDocument().addSketch(Geometry::Plane::XY());
            auto* q0 = skFin->addPoint(-20.0, -0.075); auto* q1 = skFin->addPoint(20.0, -0.075);
            auto* q2 = skFin->addPoint(20.0,  0.075); auto* q3 = skFin->addPoint(-20.0, 0.075);
            skFin->addLine(q0, q1); skFin->addLine(q1, q2); skFin->addLine(q2, q3); skFin->addLine(q3, q0);
            auto exFin = std::make_unique<Model::ExtrudeFeature>(wsFin.partDocument().nextObjectId());
            exFin->setName(QStringLiteral("ThinFin015"));
            exFin->setSketch(skFin);
            exFin->setDepth(20.0);
            wsFin.partDocument().addFeature(std::move(exFin));
            wsFin.partDocument().recompute();
            const auto finTopo = Workspace::BRepTopologyExtractor::extract(wsFin);
            assert(finTopo.entities.size() == 1);
            for (const auto& f : finTopo.entities[0].faces) {
                const auto ref = finTopo.lookupTopoRef(f.id);
                assert(ref.has_value() && finTopo.lookupHandle(*ref, wsFin) == f.id);
            }
            for (const auto& e : finTopo.entities[0].edges) {
                const auto ref = finTopo.lookupTopoRef(e.id);
                assert(ref.has_value() && finTopo.lookupHandle(*ref, wsFin) == e.id);
            }
        }

        const QJsonObject multiOpJson{
            {QStringLiteral("txId"), QStringLiteral("tx-multi-split-chamfer")},
            {QStringLiteral("actor"), QStringLiteral("AiCoPilot")},
            {QStringLiteral("ops"), QJsonArray{
                QJsonObject{
                    {QStringLiteral("op"), QStringLiteral("CreateFeatureOp")},
                    {QStringLiteral("featureId"), -1},
                    {QStringLiteral("typeId"), QStringLiteral("solid.split_body")},
                    {QStringLiteral("name"), QStringLiteral("ClampSplit")},
                    {QStringLiteral("params"), QJsonObject{
                        {QStringLiteral("targetBodyId"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("ObjectIdRef")}, {QStringLiteral("val"), QStringLiteral("B1")}}},
                        {QStringLiteral("clampGapMm"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("LengthMm")}, {QStringLiteral("val"), 2.0}}},
                        {QStringLiteral("splitPlane"), Model::ParamValue::fromPlane(Geometry::Plane(Geometry::Point3(50.0, 0.0, 0.0), Geometry::Vector3::unitX())).toJson()}
                    }}
                },
                QJsonObject{
                    {QStringLiteral("op"), QStringLiteral("CreateFeatureOp")},
                    {QStringLiteral("featureId"), -1},
                    {QStringLiteral("typeId"), QStringLiteral("solid.chamfer")},
                    {QStringLiteral("name"), QStringLiteral("Half2Chamfer")},
                    {QStringLiteral("params"), QJsonObject{
                        {QStringLiteral("distanceMm"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("LengthMm")}, {QStringLiteral("val"), 2.0}}},
                        {QStringLiteral("tangentPropagation"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("Boolean")}, {QStringLiteral("val"), false}}},
                        {QStringLiteral("chamferAllEdges"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("Boolean")}, {QStringLiteral("val"), false}}},
                        {QStringLiteral("edgeRefs"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("TopoRefList")}, {QStringLiteral("val"), QJsonArray{b2EdgeHandle}}}}
                    }}
                }
            }}
        };
        Model::CadTransaction multiTx;
        QString txErr;
        assert(Model::CadTransaction::fromJson(multiOpJson, multiTx, &txErr));
        assert(wsSplit.executeTransaction(multiTx, nullptr, &txErr));
        // Expected volume: 98 * 40 * 20 - (0.5 * 2 * 2 * 20) = 78400 - 40 = 78360 mm^3!
        const double actualSplitChamferVol = Workspace::VerifierLoop::evaluateWorkspace(wsSplit).totalVolumeMm3;
        assert(std::abs(actualSplitChamferVol - 78360.0) <= 1e-2);
    }

    // F3. Windows MCP Content-Length binary framing (with \r\n inside JSON) + malformed Content-Length crash guard
    {
        QProcess worker;
        worker.start(findWorkerExePath(), {QStringLiteral("--mode=sandbox-rpc")});
        assert(worker.waitForStarted(5000));

        // 1. Malformed Content-Length header MUST NOT crash worker!
        assert(worker.write("Content-Length: not_an_integer\r\n\r\n") > 0);
        worker.waitForBytesWritten(2000);

        // 2. Pretty-printed JSON with \r\n newlines inside MCP Content-Length frame MUST NOT deadlock or emit \r\r\n\r\r\n!
        const QByteArray prettyBody =
            "{\r\n"
            "  \"jsonrpc\": \"2.0\",\r\n"
            "  \"id\": 777,\r\n"
            "  \"method\": \"ping\"\r\n"
            "}";
        const QByteArray framedReq = "Content-Length: " + QByteArray::number(prettyBody.size()) + "\r\n\r\n" + prettyBody;
        assert(worker.write(framedReq) == framedReq.size());
        worker.waitForBytesWritten(2000);

        QByteArray rxBuf;
        while (!rxBuf.contains("\"id\":777") && !rxBuf.contains("\"id\": 777")) {
            assert(worker.waitForReadyRead(4000));
            rxBuf.append(worker.readAllStandardOutput());
        }
        assert(!rxBuf.contains("\r\r\n"));
        assert(rxBuf.contains("Content-Length: ") && rxBuf.contains("\r\n\r\n"));

        const QByteArray shutBody = "{\"jsonrpc\":\"2.0\",\"id\":778,\"method\":\"sandbox.shutdown\"}";
        const QByteArray shutReq = "Content-Length: " + QByteArray::number(shutBody.size()) + "\r\n\r\n" + shutBody;
        assert(worker.write(shutReq) == shutReq.size());
        assert(worker.waitForFinished(5000));
        assert(worker.exitStatus() == QProcess::NormalExit && worker.exitCode() == 0);
    }

    // F4. CpuOrthoIdShader thin-plate occlusion (1.5 mm plate on 200x200 XY sheet at z in [0, 1.5];
    //     rear boss at z in [-0.8, 0] MUST be 100% occluded in Front (+Z eye) view while visible in Top (+Y eye) view!)
    {
        Workspace::CadWorkspaceDocument wsThin;
        auto addBoxBody = [&](const QString& name, double halfW, double z0, double depth) {
            auto* sk = wsThin.partDocument().addSketch(Geometry::Plane(Geometry::Point3(0, 0, z0), Geometry::Vector3::unitZ()));
            auto* a = sk->addPoint(-halfW, -halfW);
            auto* b = sk->addPoint(halfW, -halfW);
            auto* c = sk->addPoint(halfW, halfW);
            auto* d = sk->addPoint(-halfW, halfW);
            sk->addLine(a, b); sk->addLine(b, c); sk->addLine(c, d); sk->addLine(d, a);
            auto ex = std::make_unique<Model::ExtrudeFeature>(wsThin.partDocument().nextObjectId());
            ex->setName(name);
            ex->setSketch(sk);
            ex->setDepth(depth);
            ex->setMergeResult(false);
            wsThin.partDocument().addFeature(std::move(ex));
        };
        addBoxBody(QStringLiteral("ThinFrontSheet"), 100.0, 0.0, 1.5);
        addBoxBody(QStringLiteral("ThinRearBoss"), 15.0, -0.8, 0.8);
        wsThin.partDocument().recompute();

        const auto thinOrtho = Workspace::CpuOrthoIdShader::renderQuadSheet(wsThin);
        assert(thinOrtho.success);
        const auto frontEdgesIt = thinOrtho.visibleEdgesByView.find(QStringLiteral("front"));
        assert(frontEdgesIt != thinOrtho.visibleEdgesByView.end() && !frontEdgesIt->second.empty());
        for (const QString& eh : frontEdgesIt->second) {
            assert(!eh.startsWith(QLatin1String("B2.")));
        }
        for (const auto& lbl : thinOrtho.placedLabels) {
            if (lbl.viewId == QLatin1String("front")) {
                assert(!lbl.handle.startsWith(QLatin1String("B2")));
            }
        }
        // Confirm B2 IS genuinely visible from +Y ("top" view) where it protrudes to z = -0.8 below the sheet:
        bool b2SeenInTop = false;
        const auto topFacesIt = thinOrtho.visibleFacesByView.find(QStringLiteral("top"));
        if (topFacesIt != thinOrtho.visibleFacesByView.end()) {
            for (const QString& fh : topFacesIt->second) {
                if (fh.startsWith(QLatin1String("B2."))) b2SeenInTop = true;
            }
        }
        assert(b2SeenInTop);
    }

    // F5. Rotated (45 deg) + Inch-Scaled (25.4x) ScanTransform in CadContextSnapshot (8-corner AABB) & ScanAnalyticQueryEngine (M10 stud)
    //     + Loft BSplineSurface in HlrSvgExporter
    {
        // Build raw mesh in INCHES (1/25.4 scale of synthetic scan!) on [0, 4] x [0, 4] in -> rotated 45 deg around Z!
        auto mmMesh = buildSyntheticMultiFeatureScanMesh();
        std::vector<float> inchVerts(mmMesh->vertexFloatCount());
        const float* srcV = mmMesh->vertexData();
        for (std::size_t i = 0; i < inchVerts.size(); ++i) {
            inchVerts[i] = static_cast<float>((srcV[i] + 80.0f) / 25.4f); // Non-negative [0, 6.3] in so min=(0,0,..), max=(6.3,6.3,..)
        }
        auto inchMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(inchVerts), {}, true);
        auto inchBvh = Scan::ScanBvh::build(inchMesh);

        Workspace::CadWorkspaceDocument wsScaled;
        wsScaled.scanState().hasState = true;
        wsScaled.scanState().transform.scale = 25.4;
        const double c45 = std::cos(kPi / 4.0), s45 = std::sin(kPi / 4.0);
        wsScaled.scanState().transform.alignmentMatrix.setIdentity();
        wsScaled.scanState().transform.alignmentMatrix(0, 0) = c45;
        wsScaled.scanState().transform.alignmentMatrix(0, 1) = -s45;
        wsScaled.scanState().transform.alignmentMatrix(1, 0) = s45;
        wsScaled.scanState().transform.alignmentMatrix(1, 1) = c45;
        wsScaled.scanState().cropActive = true;
        wsScaled.scanState().cropBox = inchMesh->bounds();
        wsScaled.scanState().liveSectionActive = true;
        wsScaled.scanState().liveSectionOrigin = wsScaled.scanState().transform.rawToWorld(
            Eigen::Vector3d(50.0 / 25.4, 100.0 / 25.4, 100.0 / 25.4));
        wsScaled.scanState().liveSectionNormal = Eigen::Vector3d::UnitZ();
        wsScaled.setRawScanResources(inchMesh, inchBvh);
        auto* dagSk = wsScaled.partDocument().addSketch(Geometry::Plane::XY());
        {
            auto* q0 = dagSk->addPoint(0, 0); auto* q1 = dagSk->addPoint(20, 0);
            auto* q2 = dagSk->addPoint(20, 15); auto* q3 = dagSk->addPoint(0, 15);
            dagSk->addLine(q0, q1); dagSk->addLine(q1, q2); dagSk->addLine(q2, q3); dagSk->addLine(q3, q0);
        }

        const auto snapScaled = Workspace::CadContextSnapshotBuilder::capture(wsScaled);
        const QJsonObject wbox = snapScaled.globalAndScan.value(QStringLiteral("worldBBoxMm")).toObject();
        const QJsonArray bMin = wbox.value(QStringLiteral("min")).toArray();
        const QJsonArray bMax = wbox.value(QStringLiteral("max")).toArray();
        // A 160x160 mm square rotated 45 deg around Z has X-span = 160 * sqrt(2) = 226.27 mm (NOT 0.0 mm!)
        assert((bMax[0].toDouble() - bMin[0].toDouble()) > 200.0);
        const QJsonObject cbox = snapScaled.globalAndScan.value(QStringLiteral("activeCropBoxMm")).toObject();
        assert((cbox.value(QStringLiteral("max")).toArray()[0].toDouble() -
                cbox.value(QStringLiteral("min")).toArray()[0].toDouble()) > 200.0);
        assert(!snapScaled.globalAndScan.value(QStringLiteral("liveSectionPolylines2D")).toArray().isEmpty());
        assert(snapScaled.globalAndScan.value(QStringLiteral("scanTransformMatrix4x4")).isArray());
        const QJsonArray dagNodes = snapScaled.parametricDag.value(QStringLiteral("nodes")).toArray();
        assert(!dagNodes.isEmpty());
        assert(dagNodes[0].toObject().contains(QStringLiteral("support")));
        assert(dagNodes[0].toObject().value(QStringLiteral("closedProfiles")).toInt(0) == 1);

        // Stud raw position was (-30 + 80, 20 + 80, 26 + 80) / 25.4 = (50, 100, 106) / 25.4 -> world = R45 * (50, 100, 106)
        const Eigen::Vector3d studClickWorld = wsScaled.scanState().transform.rawToWorld(
            Eigen::Vector3d(50.0 / 25.4, 100.0 / 25.4, 106.0 / 25.4));
        const auto studScaled = Workspace::ScanAnalyticQueryEngine::executeJson(wsScaled, QJsonObject{
            {QStringLiteral("queryType"), QStringLiteral("scan.extract_stud")},
            {QStringLiteral("seedPointWorld"), QJsonArray{studClickWorld.x(), studClickWorld.y(), studClickWorld.z()}},
            {QStringLiteral("radiusMm"), 22.0}
        });
        assert(studScaled.valid);
        assert(std::abs(studScaled.radiusMm - 5.0) <= 0.2);
        assert(studScaled.suggestedThread == QLatin1String("M10"));

        // Freeform BSplineSurface Loft + Counterbore hole through HlrSvgExporter
        Workspace::CadWorkspaceDocument wsLoft;
        auto addRectSk = [&](double z, double hw, double hh) {
            auto* sk = wsLoft.partDocument().addSketch(Geometry::Plane(Geometry::Point3(0, 0, z), Geometry::Vector3::unitZ()));
            auto* a = sk->addPoint(-hw, -hh); auto* b = sk->addPoint(hw, -hh);
            auto* c = sk->addPoint(hw, hh);   auto* d = sk->addPoint(-hw, hh);
            sk->addLine(a, b); sk->addLine(b, c); sk->addLine(c, d); sk->addLine(d, a);
            return sk;
        };
        auto* s0 = addRectSk(0.0, 35.0, 25.0);
        auto* s1 = addRectSk(20.0, 22.0, 32.0);
        auto* s2 = addRectSk(45.0, 28.0, 18.0);
        auto loft = std::make_unique<Model::LoftFeature>(wsLoft.partDocument().nextObjectId());
        loft->setSectionSketches({s0, s1, s2});
        loft->setRuled(false); // Smooth C2 BSplineSurface!
        auto* loftRaw = loft.get();
        wsLoft.partDocument().addFeature(std::move(loft));
        wsLoft.partDocument().recompute();
        assert(loftRaw->isValid());

        auto cbHole = std::make_unique<Model::HoleWizardFeature>(wsLoft.partDocument().nextObjectId());
        cbHole->setTargetBody(loftRaw);
        cbHole->setBoltSize(QStringLiteral("M10"));
        cbHole->setHoleType(Model::HoleType::Counterbore);
        cbHole->setThroughAll(true);
        cbHole->setEntryPoint(Eigen::Vector3d(0.0, 0.0, 45.0));
        cbHole->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
        wsLoft.partDocument().addFeature(std::move(cbHole));
        wsLoft.partDocument().recompute();

        const auto loftHlr = Workspace::HlrSvgExporter::exportQuadSheetSvg(wsLoft);
        assert(loftHlr.success && loftHlr.visibleSegmentCount > 10 && loftHlr.hiddenSegmentCount > 4);
    }

    // F6. Strict Zero-Copy Shared Memory proof under VerifierLoop (StlCollision + TIG) & Extrude(UpToStl) + 4 Concurrent Workers
    {
        auto rawMesh = buildSyntheticMultiFeatureScanMesh();
        auto bvh = Scan::ScanBvh::build(rawMesh);
        const std::string shmName = "TubeCAD_Stage3_ZeroCopy4W_" + QUuid::createUuid().toString(QUuid::Id128).toStdString();
        std::string pubErr;
        auto pub = Scan::ScanSharedMemoryPublisher::publish(shmName, *rawMesh, *bvh, &pubErr);
        assert(pub != nullptr && pubErr.empty());

        const auto att = Scan::ScanSharedMemoryClient::attachReadOnly(shmName);
        assert(att.valid && att.mesh && att.bvh);
        assert(att.mesh->isSharedMemoryMapped() && !att.mesh->hasMaterializedVectorCopy());

        // Exercise Extrude(UpToStl) AND VerifierLoop (StlCollisionClearanceMap + TigTorchClearanceChecker) on mapped mesh:
        Workspace::CadWorkspaceDocument wsZeroCopy;
        wsZeroCopy.setRawScanResources(att.mesh, att.bvh);
        auto* skUp = wsZeroCopy.partDocument().addSketch(
            Geometry::Plane(Geometry::Point3(20.0, 20.0, 55.0), Geometry::Vector3(0.0, 0.0, -1.0)));
        {
            auto* a = skUp->addPoint(-12, -12); auto* b = skUp->addPoint(12, -12);
            auto* c = skUp->addPoint(12, 12);   auto* d = skUp->addPoint(-12, 12);
            skUp->addLine(a, b); skUp->addLine(b, c); skUp->addLine(c, d); skUp->addLine(d, a);
        }
        Model::CadTransaction upTx;
        Model::ParamBag upBag;
        upBag.setObjectRef(QStringLiteral("sketchId"), skUp->id());
        upBag.setEnum(QStringLiteral("directionMode"), QStringLiteral("UpToStl"), 4);
        upBag.setLength(QStringLiteral("weldOffsetGapMm"), 1.5);
        upTx.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.extrude"), QStringLiteral("BossUpToStl"), upBag});
        QString upErr;
        assert(wsZeroCopy.executeTransaction(upTx, nullptr, &upErr));

        TubeCore::CutWeldMemberSpec hSpec;
        hSpec.name = QStringLiteral("Hdr"); hSpec.startPoint = {-50, 20, 50}; hSpec.endPoint = {50, 20, 50};
        hSpec.outerDiameterMm = 38.0; hSpec.wallThicknessMm = 2.5;
        const int hId = wsZeroCopy.tubeAssembly().addCutWeldMember(hSpec);
        TubeCore::CutWeldMemberSpec bSpec;
        bSpec.name = QStringLiteral("Br"); bSpec.startPoint = {0, 20, 50}; bSpec.endPoint = {0, 20, 120};
        bSpec.outerDiameterMm = 32.0; bSpec.wallThicknessMm = 2.0;
        const int bId = wsZeroCopy.tubeAssembly().addCutWeldMember(bSpec);
        TubeCore::NotchRequest nr; nr.headerId = hId; nr.branchId = bId; nr.wallMode = TubeCore::LaserWallMode::InnerDiameter;
        const auto nres = TubeCore::TubeNotchEngine::applyNotch(wsZeroCopy.tubeAssembly(), nr);
        assert(nres.success);
        wsZeroCopy.tubeAssembly().setNotchedShape(bId, nres.notchedShape);

        const auto zcRep = Workspace::VerifierLoop::evaluateWorkspace(wsZeroCopy);
        assert(zcRep.geometryValid && zcRep.totalVolumeMm3 > 1000.0);
        // MUST STILL BE 100% ZERO-COPY (0 materialized std::vector<float> heap copy)!
        assert(!att.mesh->hasMaterializedVectorCopy());

        // Spawn 4 concurrent tubecad_worker processes attached simultaneously to the same read-only shared memory!
        std::vector<std::unique_ptr<QProcess>> pool(4);
        for (int w = 0; w < 4; ++w) {
            pool[w] = std::make_unique<QProcess>();
            pool[w]->start(findWorkerExePath(), {
                QStringLiteral("--mode=sandbox-rpc"),
                QStringLiteral("--shm-scan=%1").arg(QString::fromStdString(shmName))
            });
        }
        for (int w = 0; w < 4; ++w) assert(pool[w]->waitForStarted(5000));
        for (int w = 0; w < 4; ++w) {
            const auto r = sendRpcLine(*pool[w], QJsonObject{
                {QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), 10 + w},
                {QStringLiteral("method"), QStringLiteral("scan.query_analytic")},
                {QStringLiteral("params"), QJsonObject{
                    {QStringLiteral("queryType"), QStringLiteral("scan.raycast")},
                    {QStringLiteral("seedPointWorld"), QJsonArray{25.0, 25.0, 90.0}},
                    {QStringLiteral("directionWorld"), QJsonArray{0.0, 0.0, -1.0}}
                }}
            });
            const QJsonObject res = r.value(QStringLiteral("result")).toObject();
            assert(res.value(QStringLiteral("valid")).toBool() && res.value(QStringLiteral("hit")).toBool());
            assert(std::abs(res.value(QStringLiteral("distanceMm")).toDouble() - 75.0) <= 1e-3);
            sendRpcLine(*pool[w], QJsonObject{
                {QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), 90 + w},
                {QStringLiteral("method"), QStringLiteral("sandbox.shutdown")}
            });
        }
        for (int w = 0; w < 4; ++w) {
            assert(pool[w]->waitForFinished(5000) && pool[w]->exitCode() == 0);
        }
    }

    std::cout << "[Suite F] PASS\n";
}

} // namespace

int main(int argc, char** argv)
{
    std::cout << std::unitbuf;
    QCoreApplication app(argc, argv);
    runSuiteA_TopologySnapshotAndAnalyticScan();
    runSuiteB_VisualSensors();
    runSuiteC_SharedMemoryCrossProcess();
    runSuiteD_VerifierAndWorkerModes();
    runSuiteE_AdversarialEdgeCasesAndErrorPaths();
    runSuiteF_ReviewerAdversarialRegressions();
    std::cout << "ALL STAGE 3 SANDBOX & SENSORS TESTS PASSED!\n";
    return 0;
}
