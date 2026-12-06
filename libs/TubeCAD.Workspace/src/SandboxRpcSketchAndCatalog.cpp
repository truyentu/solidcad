// libs/TubeCAD.Workspace/src/SandboxRpcSketchAndCatalog.cpp
// Layer 2 MCP Catalog + Web-P2 Sketch 60 FPS SolveDrag, Catalogs & Zero-Temp-File STEP Bytes Import (ZERO VTK/QtGui).

#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include "SandboxRpcCadTools.h"
#include "SandboxRpcSheetMetalTools.h"
#include "SandboxRpcSurfaceTools.h"
#include "WebSceneTessellatorInternal.h"

#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/TubeCore/TubeDieCatalog.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/TcmsFormatV1.h>

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace TubeCAD::Workspace {

namespace {

constexpr int kRpcInvalidParams = -32602;
constexpr int kRpcApplicationError = -32000;

QJsonArray vec3Arr(double x, double y, double z)
{
    return QJsonArray{x, y, z};
}

QJsonObject buildMcpToolsCatalog()
{
    auto makeTool = [](const QString& name, const QString& desc) {
        return QJsonObject{
            {QStringLiteral("name"), name},
            {QStringLiteral("description"), desc},
            {QStringLiteral("inputSchema"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}}}
        };
    };
    QJsonArray tools{
        makeTool(QStringLiteral("workspace.capture_snapshot"), QStringLiteral("Capture 4-tier CadContextSnapshot v1 (Compact|Standard|Full) + optional Ortho 2x2 PNG & TKHLR SVG.")),
        makeTool(QStringLiteral("scan.query_analytic"), QStringLiteral("Run < 5ms Point2CAD analytic primitive query (fit_plane, fit_cylinder, extract_stud, raycast, live_section) on raw STL/BVH.")),
        makeTool(QStringLiteral("sandbox.verify_candidate"), QStringLiteral("Verify a candidate CadTransaction in an isolated fork across BRepCheck, DangEL, SIR, TopoRef v2, SolveSpace & 5 DFM Oracles.")),
        makeTool(QStringLiteral("workspace.stage_or_commit"), QStringLiteral("Stage a GhostPreview or CommitUndoable CadTransaction with lossless B1.F*/B1.E* -> TopoRef v2 resolution.")),
        makeTool(QStringLiteral("scan.attach_shared_memory"), QStringLiteral("Attach zero-copy Read-Only Shared Memory ImmutableRawMesh + ScanBvh section.")),
        makeTool(QStringLiteral("workspace.load"), QStringLiteral("Load a .tcproj v2/v3 workspace file or inline JSON."))
    };
    for (const QJsonValue& tv : detail::buildCopilotV2ToolsListJson()) tools.append(tv);
    for (const QJsonValue& sv : detail::buildSurfaceToolsListJson()) tools.append(sv);
    return QJsonObject{{QStringLiteral("tools"), tools}};
}

QJsonArray buildDomainOpSchemasJson()
{
    auto opObj = [](const QString& id, const QString& label, const QString& tab, const QJsonArray& fields) {
        return QJsonObject{
            {QStringLiteral("domainTypeId"), id},
            {QStringLiteral("displayName"), label},
            {QStringLiteral("tab"), tab},
            {QStringLiteral("parameters"), fields}
        };
    };
    auto pField = [](const QString& key, const QString& label, const QString& kind, const QJsonValue& defVal) {
        return QJsonObject{
            {QStringLiteral("key"), key},
            {QStringLiteral("displayLabel"), label},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("defaultVal"), defVal}
        };
    };
    QJsonArray schemas{
        opObj(QStringLiteral("scan.crop_box"), QStringLiteral("Workzone Crop Box"), QStringLiteral("ScanPrep"), QJsonArray{
            pField(QStringLiteral("active"), QStringLiteral("Active"), QStringLiteral("Boolean"), true),
            pField(QStringLiteral("minMm"), QStringLiteral("Min Corner (mm)"), QStringLiteral("Vec3Mm"), vec3Arr(-100, -100, -100)),
            pField(QStringLiteral("maxMm"), QStringLiteral("Max Corner (mm)"), QStringLiteral("Vec3Mm"), vec3Arr(100, 100, 100))
        }),
        opObj(QStringLiteral("scan.set_transform"), QStringLiteral("Scan Transform"), QStringLiteral("ScanPrep"), QJsonArray{
            pField(QStringLiteral("scale"), QStringLiteral("Scale"), QStringLiteral("LengthMm"), 1.0),
            pField(QStringLiteral("translationMm"), QStringLiteral("Translation"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 0)),
            pField(QStringLiteral("reset"), QStringLiteral("Reset Identity"), QStringLiteral("Boolean"), false)
        }),
        opObj(QStringLiteral("scan.caliper_scale"), QStringLiteral("2-Point Caliper Scale"), QStringLiteral("ScanPrep"), QJsonArray{
            pField(QStringLiteral("pointA"), QStringLiteral("Point A"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 0)),
            pField(QStringLiteral("pointB"), QStringLiteral("Point B"), QStringLiteral("Vec3Mm"), vec3Arr(100, 0, 0)),
            pField(QStringLiteral("realDistanceMm"), QStringLiteral("Known Distance"), QStringLiteral("LengthMm"), 100.0)
        }),
        opObj(QStringLiteral("scan.align_321"), QStringLiteral("3-2-1 Vehicle Alignment"), QStringLiteral("ScanPrep"), QJsonArray{
            pField(QStringLiteral("primaryPlaneNormal"), QStringLiteral("Primary +Z Normal"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 1)),
            pField(QStringLiteral("secondaryAxisDir"), QStringLiteral("Secondary +X Axis"), QStringLiteral("Vec3Mm"), vec3Arr(1, 0, 0)),
            pField(QStringLiteral("originPoint"), QStringLiteral("Origin Point"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 0)),
            pField(QStringLiteral("flipPrimary"), QStringLiteral("Flip Primary"), QStringLiteral("Boolean"), false),
            pField(QStringLiteral("flipSecondary"), QStringLiteral("Flip Secondary"), QStringLiteral("Boolean"), false)
        }),
        opObj(QStringLiteral("scan.symmetry_plane"), QStringLiteral("Symmetry Plane ICP"), QStringLiteral("ScanPrep"), QJsonArray{
            pField(QStringLiteral("leftPoint"), QStringLiteral("Left Seed"), QStringLiteral("Vec3Mm"), vec3Arr(-50, 0, 0)),
            pField(QStringLiteral("rightPoint"), QStringLiteral("Right Seed"), QStringLiteral("Vec3Mm"), vec3Arr(50, 0, 0)),
            pField(QStringLiteral("icpIterations"), QStringLiteral("ICP Iterations"), QStringLiteral("Integer"), 5)
        }),
        opObj(QStringLiteral("scan.clean_islands"), QStringLiteral("Clean Disconnected Islands"), QStringLiteral("ScanPrep"), QJsonArray{
            pField(QStringLiteral("minIslandRatio"), QStringLiteral("Min Island Ratio"), QStringLiteral("LengthMm"), 0.005),
            pField(QStringLiteral("minIslandTriangles"), QStringLiteral("Min Island Triangles"), QStringLiteral("Integer"), 500)
        }),
        opObj(QStringLiteral("scan.set_live_section"), QStringLiteral("Live Section Slice"), QStringLiteral("DatumSlice"), QJsonArray{
            pField(QStringLiteral("active"), QStringLiteral("Active"), QStringLiteral("Boolean"), true),
            pField(QStringLiteral("autoClip"), QStringLiteral("Auto-Clip Foreground"), QStringLiteral("Boolean"), false),
            pField(QStringLiteral("originMm"), QStringLiteral("Slice Origin"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 0)),
            pField(QStringLiteral("normal"), QStringLiteral("Slice Normal"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 1))
        }),
        opObj(QStringLiteral("scan.add_datum"), QStringLiteral("Add Extracted Datum"), QStringLiteral("DatumSlice"), QJsonArray{
            pField(QStringLiteral("datumKind"), QStringLiteral("Datum Kind"), QStringLiteral("EnumChoice"), QStringLiteral("PointAndAxis")),
            pField(QStringLiteral("pointMm"), QStringLiteral("Datum Point"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 0)),
            pField(QStringLiteral("axisP1Mm"), QStringLiteral("Axis Start"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 0)),
            pField(QStringLiteral("axisP2Mm"), QStringLiteral("Axis End"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 50))
        }),
        opObj(QStringLiteral("tube.bent_member"), QStringLiteral("Route Bent Tube"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("dieId"), QStringLiteral("Bending Die"), QStringLiteral("String"), QString()),
            pField(QStringLiteral("role"), QStringLiteral("Role"), QStringLiteral("EnumChoice"), QStringLiteral("MainHoop")),
            pField(QStringLiteral("piPoints"), QStringLiteral("PI Points"), QStringLiteral("Vec3ListMm"), QJsonArray{}),
            pField(QStringLiteral("outerDiameterMm"), QStringLiteral("OD"), QStringLiteral("LengthMm"), 48.3),
            pField(QStringLiteral("wallThicknessMm"), QStringLiteral("Wall"), QStringLiteral("LengthMm"), 3.0),
            pField(QStringLiteral("clrMm"), QStringLiteral("CLR"), QStringLiteral("LengthMm"), 145.0),
            pField(QStringLiteral("minClampLengthMm"), QStringLiteral("Min Clamp"), QStringLiteral("LengthMm"), 75.0)
        }),
        opObj(QStringLiteral("tube.cut_weld_member"), QStringLiteral("Straight Cut-Weld Tube"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("role"), QStringLiteral("Role"), QStringLiteral("EnumChoice"), QStringLiteral("CrossBar")),
            pField(QStringLiteral("startPoint"), QStringLiteral("Start Point"), QStringLiteral("Vec3Mm"), vec3Arr(0, 0, 0)),
            pField(QStringLiteral("endPoint"), QStringLiteral("End Point"), QStringLiteral("Vec3Mm"), vec3Arr(500, 0, 0)),
            pField(QStringLiteral("outerDiameterMm"), QStringLiteral("OD"), QStringLiteral("LengthMm"), 42.4),
            pField(QStringLiteral("wallThicknessMm"), QStringLiteral("Wall"), QStringLiteral("LengthMm"), 2.6)
        }),
        opObj(QStringLiteral("tube.notch"), QStringLiteral("2-Click Tube Notch"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("branchId"), QStringLiteral("Branch Tube"), QStringLiteral("ObjectIdRef"), QStringLiteral("T2")),
            pField(QStringLiteral("headerId"), QStringLiteral("Header Tube"), QStringLiteral("ObjectIdRef"), QStringLiteral("T1")),
            pField(QStringLiteral("notchType"), QStringLiteral("Type"), QStringLiteral("EnumChoice"), QStringLiteral("Cope")),
            pField(QStringLiteral("wallMode"), QStringLiteral("Laser Wall Mode"), QStringLiteral("EnumChoice"), QStringLiteral("InnerDiameter")),
            pField(QStringLiteral("weldGapMm"), QStringLiteral("Weld Gap"), QStringLiteral("LengthMm"), 0.0),
            pField(QStringLiteral("flipKeepSide"), QStringLiteral("Flip Keep Side"), QStringLiteral("Boolean"), false)
        }),
        opObj(QStringLiteral("tube.auto_notch_all"), QStringLiteral("Auto-Notch All"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("wallMode"), QStringLiteral("Laser Wall Mode"), QStringLiteral("EnumChoice"), QStringLiteral("InnerDiameter")),
            pField(QStringLiteral("weldGapMm"), QStringLiteral("Weld Gap"), QStringLiteral("LengthMm"), 0.0)
        }),
        opObj(QStringLiteral("tube.mirror"), QStringLiteral("Mirror Tube"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("sourceMemberId"), QStringLiteral("Source Tube"), QStringLiteral("ObjectIdRef"), QStringLiteral("T1")),
            pField(QStringLiteral("planeName"), QStringLiteral("Mirror Plane"), QStringLiteral("EnumChoice"), QStringLiteral("YZ"))
        }),
        opObj(QStringLiteral("tube.corner_gusset"), QStringLiteral("Corner Gusset Plate"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("tubeAId"), QStringLiteral("Tube A"), QStringLiteral("ObjectIdRef"), QStringLiteral("T1")),
            pField(QStringLiteral("tubeBId"), QStringLiteral("Tube B"), QStringLiteral("ObjectIdRef"), QStringLiteral("T2")),
            pField(QStringLiteral("legLengthMm"), QStringLiteral("Leg Length"), QStringLiteral("LengthMm"), 80.0),
            pField(QStringLiteral("thicknessMm"), QStringLiteral("Thickness"), QStringLiteral("LengthMm"), 4.0),
            pField(QStringLiteral("weldGapMm"), QStringLiteral("Weld Gap"), QStringLiteral("LengthMm"), 1.0),
            pField(QStringLiteral("lighteningHoleDiaMm"), QStringLiteral("Lightening Hole"), QStringLiteral("LengthMm"), 0.0),
            pField(QStringLiteral("applyTabSlot"), QStringLiteral("Tab & Slot"), QStringLiteral("Boolean"), false)
        }),
        opObj(QStringLiteral("tube.end_cap"), QStringLiteral("Tube End Cap"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("tubeId"), QStringLiteral("Tube"), QStringLiteral("ObjectIdRef"), QStringLiteral("T1")),
            pField(QStringLiteral("endSelect"), QStringLiteral("End"), QStringLiteral("EnumChoice"), QStringLiteral("FinishEnd")),
            pField(QStringLiteral("direction"), QStringLiteral("Direction"), QStringLiteral("EnumChoice"), QStringLiteral("Outward")),
            pField(QStringLiteral("thicknessMm"), QStringLiteral("Thickness"), QStringLiteral("LengthMm"), 3.0),
            pField(QStringLiteral("weldSetbackMm"), QStringLiteral("Weld Setback"), QStringLiteral("LengthMm"), 1.5)
        })
    };
    for (const QJsonValue& sv : detail::buildCopilotV2DomainOpSchemasJson()) schemas.append(sv);
    for (const QJsonValue& smv : detail::buildSheetMetalDomainOpSchemasJson()) schemas.append(smv);
    for (const QJsonValue& sfv : detail::buildSurfaceDomainOpSchemasJson()) schemas.append(sfv);
    return schemas;
}

} // namespace

QJsonObject SandboxRpcServer::dispatchSketchAndCatalogMethod(const QString& method,
                                                             const QJsonObject& params,
                                                             bool* outHandled,
                                                             int* outRpcErrorCode,
                                                             QString* outErrorMsg)
{
    if (outHandled) *outHandled = true;

    if (method == QLatin1String("initialize")) {
        return QJsonObject{
            {QStringLiteral("protocolVersion"), QStringLiteral("2024-11-05")},
            {QStringLiteral("capabilities"), QJsonObject{{QStringLiteral("tools"), QJsonObject{}}}},
            {QStringLiteral("serverInfo"), QJsonObject{
                {QStringLiteral("name"), QStringLiteral("tubecad-sandbox-worker")},
                {QStringLiteral("version"), QStringLiteral("1.0.0")}
            }}
        };
    }
    if (method == QLatin1String("notifications/initialized") || method == QLatin1String("ping")) {
        return QJsonObject{{QStringLiteral("ok"), true}};
    }
    if (method == QLatin1String("tools/list")) {
        return buildMcpToolsCatalog();
    }
    if (method == QLatin1String("tools/call")) {
        const QString toolName = params.value(QStringLiteral("name")).toString();
        const QJsonObject toolArgs = params.value(QStringLiteral("arguments")).toObject();
        int subCode = 0;
        QString subErr;
        const QJsonObject inner = dispatchMethod(toolName, toolArgs, &subCode, &subErr);
        const QString textPayload = subCode == 0
            ? QString::fromUtf8(QJsonDocument(inner).toJson(QJsonDocument::Compact))
            : subErr;
        return QJsonObject{
            {QStringLiteral("isError"), subCode != 0},
            {QStringLiteral("structuredContent"), inner},
            {QStringLiteral("content"), QJsonArray{
                QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), textPayload}}
            }}
        };
    }

    if (method == QLatin1String("sketch.get_state")) {
        const int sketchId = params.value(QStringLiteral("sketchId")).toInt(-1);
        Model::Sketch* sk = (sketchId > 0) ? m_workspace.partDocument().sketch(sketchId) : nullptr;
        if (!sk) {
            m_currentAppErrorCode = QStringLiteral("ERR_SKETCH_NOT_FOUND");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("Sketch ID %1 not found.").arg(sketchId);
            return {};
        }

        const Geometry::Plane& pln = sk->plane();
        const auto o = pln.origin();
        const auto n = pln.normal().normalized();
        const auto u = pln.xAxis().normalized();
        const auto v = pln.yAxis().normalized();
        const auto& hs = sk->hostSupport();
        const QString supKind = (hs.kind == Model::SketchHostKind::ReferencePlane)
            ? QStringLiteral("ReferencePlane")
            : ((hs.kind == Model::SketchHostKind::SolidFace) ? QStringLiteral("SolidFace") : QStringLiteral("Plane"));

        QJsonArray conflictIds;
        for (int cid : sk->conflictingConstraintIds()) conflictIds.append(cid);

        return QJsonObject{
            {QStringLiteral("sketchId"), sk->id()},
            {QStringLiteral("name"), sk->name().isEmpty() ? QStringLiteral("Sketch%1").arg(sk->id()) : sk->name()},
            {QStringLiteral("consumed"), m_workspace.partDocument().isSketchUsedByFeature(sk)},
            {QStringLiteral("plane"), QJsonObject{
                {QStringLiteral("origin"), vec3Arr(o.x(), o.y(), o.z())},
                {QStringLiteral("normal"), vec3Arr(n.x(), n.y(), n.z())},
                {QStringLiteral("uAxis"), vec3Arr(u.x(), u.y(), u.z())},
                {QStringLiteral("vAxis"), vec3Arr(v.x(), v.y(), v.z())}
            }},
            {QStringLiteral("support"), QJsonObject{
                {QStringLiteral("kind"), supKind},
                {QStringLiteral("referencePlaneId"), hs.referencePlaneId},
                {QStringLiteral("hostFeatureId"), hs.hostFeatureId},
                {QStringLiteral("flipNormal"), hs.flipNormal}
            }},
            {QStringLiteral("dof"), sk->degreesOfFreedom()},
            {QStringLiteral("isClosed"), sk->isClosed()},
            {QStringLiteral("closedProfileCount"), static_cast<int>(sk->closedProfiles().size())},
            {QStringLiteral("hasConflicts"), !sk->conflictingConstraintIds().empty()},
            {QStringLiteral("conflictingConstraintIds"), conflictIds},
            {QStringLiteral("snapshot"), Model::SketchStateSnapshot::capture(*sk).toJson()}
        };
    }

    if (method == QLatin1String("sketch.solve_drag")) {
        const int sketchId = params.value(QStringLiteral("sketchId")).toInt(-1);
        const Model::Sketch* origSk = (sketchId > 0) ? m_workspace.partDocument().sketch(sketchId) : nullptr;
        if (!origSk) {
            m_currentAppErrorCode = QStringLiteral("ERR_SKETCH_NOT_FOUND");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("Sketch ID %1 not found for solve_drag.").arg(sketchId);
            return {};
        }

        Model::SketchStateSnapshot snap;
        if (params.contains(QStringLiteral("baseSnapshot")) && params.value(QStringLiteral("baseSnapshot")).isObject()) {
            QString parseErr;
            if (!Model::SketchStateSnapshot::fromJson(params.value(QStringLiteral("baseSnapshot")).toObject(), snap, &parseErr)) {
                if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
                if (outErrorMsg) *outErrorMsg = parseErr.isEmpty() ? QStringLiteral("Invalid baseSnapshot.") : parseErr;
                return {};
            }
        } else {
            snap = Model::SketchStateSnapshot::capture(*origSk);
        }

        const QJsonArray movedArr = params.value(QStringLiteral("movedPoints")).toArray();
        std::vector<std::pair<int, std::pair<double, double>>> movedPts;
        movedPts.reserve(static_cast<std::size_t>(movedArr.size()));
        for (const QJsonValue& mv : movedArr) {
            const QJsonObject mo = mv.toObject();
            const int pid = mo.value(QStringLiteral("id")).toInt(-1);
            const double px = mo.value(QStringLiteral("x")).toDouble(0.0);
            const double py = mo.value(QStringLiteral("y")).toDouble(0.0);
            if (!std::isfinite(px) || !std::isfinite(py)) {
                if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
                if (outErrorMsg) *outErrorMsg = QStringLiteral("Non-finite coordinates in movedPoints.");
                return {};
            }
            if (pid > 0) movedPts.push_back({pid, {px, py}});
        }

        CadWorkspaceDocument miniWs;
        Model::Sketch* tempSk = miniWs.partDocument().addSketchWithId(origSk->id(), origSk->plane());
        tempSk->setName(origSk->name());
        const auto tSolve0 = std::chrono::steady_clock::now();
        Model::SketchStateSnapshot::restore(*tempSk, snap, movedPts.empty());
        if (!movedPts.empty()) {
            for (const auto& mp : movedPts) {
                tempSk->setPointPosition(mp.first, mp.second.first, mp.second.second);
            }
            tempSk->solve();
        }
        const double solveMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tSolve0).count();
        const Model::SketchStateSnapshot solvedSnap = Model::SketchStateSnapshot::capture(*tempSk);

        QJsonArray conflictIds;
        for (int cid : tempSk->conflictingConstraintIds()) conflictIds.append(cid);

        const bool wantTcms = params.value(QStringLiteral("returnSk2dTcms")).toBool(true);
        if (wantTcms) {
            detail::StringPoolBuilder strPool;
            detail::SceneBoundsAccumulator bounds;
            std::uint32_t skCount = 0U;
            QByteArray sk2dPayload = detail::buildSk2dSectionPayload(miniWs, strPool, bounds, skCount, /*fast2dProfilesOnly=*/true);
            std::vector<detail::RawSectionBlock> sections;
            sections.reserve(2);
            sections.push_back({{'S', 'T', 'R', 'N'}, strPool.count(), strPool.encodeSectionPayload()});
            sections.push_back({{'S', 'K', '2', 'D'}, skCount, std::move(sk2dPayload)});
            m_pendingBinaryAttachment = detail::assembleTcmsPacketV1(
                TcmsFlags::HasSk2d, m_currentRpcRequestId, m_workspace.computeWorkspaceStateHash(), bounds, sections);
        }

        return QJsonObject{
            {QStringLiteral("ok"), tempSk->conflictingConstraintIds().empty()},
            {QStringLiteral("sketchId"), tempSk->id()},
            {QStringLiteral("dof"), tempSk->degreesOfFreedom()},
            {QStringLiteral("closedProfileCount"), static_cast<int>(tempSk->closedProfiles().size())},
            {QStringLiteral("hasConflicts"), !tempSk->conflictingConstraintIds().empty()},
            {QStringLiteral("conflictingConstraintIds"), conflictIds},
            {QStringLiteral("solveTimeMs"), solveMs},
            {QStringLiteral("solvedSnapshot"), solvedSnap.toJson()},
            {QStringLiteral("hasBinaryAttachment"), !m_pendingBinaryAttachment.isEmpty()},
            {QStringLiteral("rpcRequestId"), static_cast<qint64>(m_currentRpcRequestId)}
        };
    }

    if (method == QLatin1String("workspace.get_catalogs")) {
        const TubeCore::TubeDieCatalog dieCatalog;
        QJsonArray diesArr;
        for (const auto& d : dieCatalog.allDies()) {
            diesArr.append(QJsonObject{
                {QStringLiteral("id"), d.id},
                {QStringLiteral("name"), d.name},
                {QStringLiteral("outerDiameterMm"), d.outerDiameterMm},
                {QStringLiteral("wallThicknessMm"), d.wallThicknessMm},
                {QStringLiteral("clrMm"), d.clrMm},
                {QStringLiteral("minClampLengthMm"), d.minClampLengthMm},
                {QStringLiteral("maxBendAngleDeg"), d.maxBendAngleDeg},
                {QStringLiteral("springbackDeg"), d.springbackDeg}
            });
        }
        QJsonArray boltsArr;
        for (const auto& b : Model::metricBoltCatalog()) {
            boltsArr.append(QJsonObject{
                {QStringLiteral("name"), QString::fromLatin1(b.name)},
                {QStringLiteral("nominalDiaMm"), b.nominalDiaMm},
                {QStringLiteral("clearanceDiaMm"), b.clearanceDiaMm},
                {QStringLiteral("tapDrillDiaMm"), b.tapDrillDiaMm},
                {QStringLiteral("cboreDiaMm"), b.cboreDiaMm},
                {QStringLiteral("cboreDepthMm"), b.cboreDepthMm},
                {QStringLiteral("csinkDiaMm"), b.csinkDiaMm},
                {QStringLiteral("csinkAngleDeg"), b.csinkAngleDeg},
                {QStringLiteral("din3124SocketOdMm"), b.din3124SocketOdMm}
            });
        }
        return QJsonObject{
            {QStringLiteral("featureSchema"), Model::FeatureRegistry::instance().exportAiJsonSchema()},
            {QStringLiteral("domainOpSchemas"), buildDomainOpSchemasJson()},
            {QStringLiteral("tubeDies"), diesArr},
            {QStringLiteral("metricBolts"), boltsArr},
            {QStringLiteral("sheetMetalRules"), detail::buildSheetMetalRuleCatalogJson()}
        };
    }

    if (method == QLatin1String("workspace.import_step_bytes")) {
        const QString b64 = params.value(QStringLiteral("stepBase64")).toString();
        const auto dec = QByteArray::fromBase64Encoding(
            b64.toLatin1(), QByteArray::Base64Option::AbortOnBase64DecodingErrors);
        TopoDS_Shape imported;
        QString stepErr;
        QString inlineBrepZ;
        if (b64.trimmed().isEmpty() || dec.decodingStatus != QByteArray::Base64DecodingStatus::Ok ||
            !Model::StepHardwareImporter::importStepBytes(dec.decoded, imported, stepErr) ||
            !Model::StepHardwareImporter::encodeShapeInlineBrepZ(imported, inlineBrepZ)) {
            m_currentAppErrorCode = QStringLiteral("ERR_STEP_IMPORT_FAILED");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) {
                *outErrorMsg = QStringLiteral("ERR_STEP_IMPORT_FAILED: ") +
                               (stepErr.isEmpty() ? QStringLiteral("Invalid or unreadable STEP bytes.") : stepErr);
            }
            return {};
        }

        const QString featName = params.value(QStringLiteral("name")).toString(QStringLiteral("ImportedStepBody"));
        Model::ParamBag bag;
        bag.setString(QStringLiteral("sourceStepPath"), QString());
        bag.setString(QStringLiteral("inlineBrepZ"), inlineBrepZ);
        Model::CadTransaction tx;
        tx.actor = Model::CadActorKind::UserCard;
        tx.intentSummary = QStringLiteral("Import STEP Body (%1)").arg(featName);
        tx.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.imported_body"), featName, std::move(bag)});

        m_stagedPreview.reset();
        const QString hashBefore = m_workspace.computeWorkspaceStateHash();
        Model::ExecutedCadTransaction execTx;
        QString txErr;
        if (!m_workspace.executeTransaction(tx, &execTx, &txErr)) {
            m_currentAppErrorCode = QStringLiteral("ERR_STEP_IMPORT_FAILED");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_STEP_IMPORT_FAILED: ") + txErr;
            return {};
        }
        QJsonArray createdIds;
        for (int fid : execTx.createdFeatureIds()) createdIds.append(fid);
        m_undoStack.push_back(std::move(execTx));
        m_redoStack.clear();

        const auto topo = BRepTopologyExtractor::extract(m_workspace);
        QJsonObject res{
            {QStringLiteral("imported"), true},
            {QStringLiteral("committed"), true},
            {QStringLiteral("stateHashBefore"), hashBefore},
            {QStringLiteral("stateHashAfter"), m_workspace.computeWorkspaceStateHash()},
            {QStringLiteral("createdFeatureIds"), createdIds},
            {QStringLiteral("undoDepth"), static_cast<int>(m_undoStack.size())},
            {QStringLiteral("redoDepth"), static_cast<int>(m_redoStack.size())},
            {QStringLiteral("brepWingedGraph"), topo.toJson(1)}
        };
        maybeAttachSceneTcms(res, params, false, nullptr);
        return res;
    }

    if (outHandled) *outHandled = false;
    return {};
}

} // namespace TubeCAD::Workspace
