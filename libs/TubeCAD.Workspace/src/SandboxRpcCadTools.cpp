// libs/TubeCAD.Workspace/src/SandboxRpcCadTools.cpp
// Layer 2 shared AI Co-Pilot v2 MCP/RPC tools: cad.measure, cad.cut_list_bom, cad.export_shop_pack (0% VTK/QtGui, WASM-safe).
#include "SandboxRpcCadTools.h"
#include "SandboxRpcSheetMetalTools.h"

#include <TubeCAD/Workspace/BRepTopologyExtractor.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr int kRpcInvalidParams = -32602;
constexpr int kRpcApplicationError = -32000;

QJsonArray vec3Arr(const Eigen::Vector3d& v)
{
    return QJsonArray{
        std::round(v.x() * 1e4) / 1e4,
        std::round(v.y() * 1e4) / 1e4,
        std::round(v.z() * 1e4) / 1e4
    };
}

double round4(double v) noexcept { return std::isfinite(v) ? (std::round(v * 1e4) / 1e4) : 0.0; }

bool parsePoint3(const QJsonValue& val, Eigen::Vector3d& out)
{
    if (!val.isArray()) return false;
    const QJsonArray a = val.toArray();
    if (a.size() != 3) return false;
    const double x = a[0].toDouble(std::numeric_limits<double>::quiet_NaN());
    const double y = a[1].toDouble(std::numeric_limits<double>::quiet_NaN());
    const double z = a[2].toDouble(std::numeric_limits<double>::quiet_NaN());
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
    out = Eigen::Vector3d(x, y, z);
    return true;
}

bool isStlHandle(const QJsonValue& val)
{
    if (val.isString()) {
        const QString s = val.toString().trimmed();
        return s.compare(QLatin1String("STL"), Qt::CaseInsensitive) == 0 ||
               s.compare(QLatin1String("Scan"), Qt::CaseInsensitive) == 0;
    }
    if (val.isObject()) {
        return val.toObject().value(QStringLiteral("type")).toString().compare(QLatin1String("STL"), Qt::CaseInsensitive) == 0;
    }
    return false;
}

void sampleShapeWorldPoints(const TopoDS_Shape& shape, std::vector<Eigen::Vector3d>& outPts)
{
    if (shape.IsNull()) return;
    try {
        for (TopExp_Explorer ex(shape, TopAbs_VERTEX); ex.More(); ex.Next()) {
            const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(ex.Current()));
            outPts.emplace_back(p.X(), p.Y(), p.Z());
        }
        BRepMesh_IncrementalMesh mesher(shape, 2.0, Standard_False, 0.5, Standard_False);
        for (TopExp_Explorer fx(shape, TopAbs_FACE); fx.More(); fx.Next()) {
            const TopoDS_Face f = TopoDS::Face(fx.Current());
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(f, loc);
            if (!tri.IsNull() && tri->NbNodes() > 0) {
                const gp_Trsf tr = loc.Transformation();
                const int stride = std::max(1, tri->NbNodes() / 128);
                for (int i = 1; i <= tri->NbNodes(); i += stride) {
                    const gp_Pnt p = tri->Node(i).Transformed(tr);
                    outPts.emplace_back(p.X(), p.Y(), p.Z());
                }
            }
        }
        if (outPts.empty()) {
            GProp_GProps gp;
            BRepGProp::SurfaceProperties(shape, gp);
            const gp_Pnt c = gp.CentreOfMass();
            outPts.emplace_back(c.X(), c.Y(), c.Z());
        }
    } catch (const Standard_Failure&) {
    }
}

bool resolveMeasureEntity(const CadWorkspaceDocument& ws,
                          const BRepTopologyReport& topo,
                          const std::vector<EntityShapeLookup>& lookups,
                          const QJsonValue& val,
                          Model::MeasureEntity& outEnt,
                          QString* outErr)
{
    Eigen::Vector3d pt;
    if (parsePoint3(val, pt)) {
        outEnt = Model::UniversalMeasureEngine::fromPoint(pt, Model::MeasureEntityKind::DatumPoint,
                                                          QStringLiteral("Point"), QStringLiteral("Point"));
        return true;
    }
    const QString handle = val.isString()
        ? val.toString().trimmed()
        : val.toObject().value(QStringLiteral("handle")).toString().trimmed();
    if (handle.isEmpty()) {
        if (outErr) *outErr = QStringLiteral("Empty measure entity handle.");
        return false;
    }

    // Default / named datum planes
    if (handle.compare(QLatin1String("XY"), Qt::CaseInsensitive) == 0) {
        outEnt = Model::UniversalMeasureEngine::fromPoint({0, 0, 0}, Model::MeasureEntityKind::DatumPlane, QStringLiteral("Datum"), QStringLiteral("XY"), {0, 0, 1}, true);
        return true;
    }
    if (handle.compare(QLatin1String("XZ"), Qt::CaseInsensitive) == 0) {
        outEnt = Model::UniversalMeasureEngine::fromPoint({0, 0, 0}, Model::MeasureEntityKind::DatumPlane, QStringLiteral("Datum"), QStringLiteral("XZ"), {0, 1, 0}, true);
        return true;
    }
    if (handle.compare(QLatin1String("YZ"), Qt::CaseInsensitive) == 0) {
        outEnt = Model::UniversalMeasureEngine::fromPoint({0, 0, 0}, Model::MeasureEntityKind::DatumPlane, QStringLiteral("Datum"), QStringLiteral("YZ"), {1, 0, 0}, true);
        return true;
    }
    for (const auto& rp : ws.partDocument().referencePlanes()) {
        if (handle.compare(QStringLiteral("DatumPlane_%1").arg(rp.id), Qt::CaseInsensitive) == 0 ||
            handle.compare(rp.name, Qt::CaseInsensitive) == 0) {
            const auto& o = rp.plane.origin();
            const auto& n = rp.plane.normal();
            outEnt = Model::UniversalMeasureEngine::fromPoint({o.x(), o.y(), o.z()}, Model::MeasureEntityKind::DatumPlane,
                QStringLiteral("Datum"), rp.name, {n.x(), n.y(), n.z()}, true, rp.id);
            return true;
        }
    }

    // B-Rep & Tube body/face/edge handles ("B1", "B1.F3", "B1.E2", "T1", "T1.F1")
    for (std::size_t i = 0; i < topo.entities.size() && i < lookups.size(); ++i) {
        const auto& ent = topo.entities[i];
        const auto& lk = lookups[i];
        const QString dom = ent.isSheetMetal ? QStringLiteral("SheetMetal")
                                             : (ent.isTubeMember ? QStringLiteral("Tube") : QStringLiteral("B-Rep"));
        if (ent.handle.compare(handle, Qt::CaseInsensitive) == 0) {
            outEnt = Model::MeasureEntity{};
            outEnt.kind = ent.isTubeMember ? Model::MeasureEntityKind::TubeMember : Model::MeasureEntityKind::SolidBody;
            outEnt.domainTag = dom;
            outEnt.label = ent.handle;
            outEnt.shape = lk.shape;
            outEnt.anchorPointWorld = ent.centerOfMassMm;
            outEnt.axisOriginWorld = ent.centerOfMassMm;
            outEnt.hasCenter = true;
            outEnt.sourceId = ent.objectId;
            if (!lk.shape.IsNull()) {
                GProp_GProps sp;
                BRepGProp::SurfaceProperties(lk.shape, sp);
                outEnt.areaMm2 = sp.Mass();
            }
            if (ent.isTubeMember) {
                if (const auto* tm = ws.tubeAssembly().member(ent.objectId)) {
                    outEnt.radiusMm = tm->outerRadiusMm();
                    if (tm->kind == TubeCore::TubeMemberKind::CutWeldMember) {
                        const Eigen::Vector3d d = tm->cutWeldSpec.endPoint - tm->cutWeldSpec.startPoint;
                        outEnt.lengthMm = d.norm();
                        if (d.norm() > 1e-9) {
                            outEnt.axisOrNormalWorld = d.normalized();
                            outEnt.hasAxisOrNormal = true;
                        }
                    } else {
                        outEnt.lengthMm = tm->bentValidation.totalDevelopedLengthMm;
                    }
                }
            }
            return true;
        }
        for (std::size_t fi = 0; fi < ent.faces.size() && fi < lk.orderedFaces.size(); ++fi) {
            if (ent.faces[fi].id.compare(handle, Qt::CaseInsensitive) == 0) {
                outEnt = Model::UniversalMeasureEngine::fromFace(
                    lk.orderedFaces[fi], dom, ent.faces[fi].id, ent.faces[fi].centroidMm, ent.objectId);
                return outEnt.isValid();
            }
        }
        for (std::size_t ei = 0; ei < ent.edges.size() && ei < lk.orderedEdges.size(); ++ei) {
            if (ent.edges[ei].id.compare(handle, Qt::CaseInsensitive) == 0) {
                outEnt = Model::UniversalMeasureEngine::fromEdge(
                    lk.orderedEdges[ei], dom, ent.edges[ei].id, ent.objectId);
                return outEnt.isValid();
            }
        }
    }

    if (outErr) *outErr = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown measure handle '%1'.").arg(handle);
    return false;
}

} // namespace

QJsonArray buildCopilotV2ToolsListJson()
{
    auto makeTool = [](const QString& name, const QString& desc) {
        return QJsonObject{
            {QStringLiteral("name"), name},
            {QStringLiteral("description"), desc},
            {QStringLiteral("inputSchema"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}}}
        };
    };
    QJsonArray arr{
        makeTool(QStringLiteral("cad.measure"), QStringLiteral("Measure exact single or pairwise geometry (distance, clearance, C2C, diameter, angle, delta) across B-Rep, Tube, SheetMetal, Datum, Point, and STL scan.")),
        makeTool(QStringLiteral("cad.cut_list_bom"), QStringLiteral("Generate deterministic Weldment Cut-List, Flat Plate & Sheet Metal BOM, mass summary, and DEC-SC-004 YBC CSV.")),
        makeTool(QStringLiteral("cad.export_shop_pack"), QStringLiteral("Export Fabrication Shop Pack (STEP + Tube STEP + Flat 1:1 DXF + Sheet Metal 5-Layer DXF + Bend_Tables.csv + YBC CSV + CutList BOM + Manifest + ZIP) in-memory (WASM/Web) or to allowed disk path."))
    };
    for (const QJsonValue& smt : buildSheetMetalToolsListJson()) arr.append(smt);
    return arr;
}

QJsonArray buildCopilotV2DomainOpSchemasJson()
{
    auto opObj = [](const QString& id, const QString& label, const QString& tab, const QJsonArray& fields) {
        return QJsonObject{{QStringLiteral("domainTypeId"), id}, {QStringLiteral("displayName"), label},
                           {QStringLiteral("tab"), tab}, {QStringLiteral("parameters"), fields}};
    };
    auto pField = [](const QString& key, const QString& label, const QString& kind, const QJsonValue& defVal) {
        return QJsonObject{{QStringLiteral("key"), key}, {QStringLiteral("displayLabel"), label},
                           {QStringLiteral("kind"), kind}, {QStringLiteral("defaultVal"), defVal}};
    };
    return QJsonArray{
        opObj(QStringLiteral("tube.sketch_chain"), QStringLiteral("Sketch Chain Tubes"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("sketchId"), QStringLiteral("Sketch"), QStringLiteral("ObjectIdRef"), QStringLiteral("S1")),
            pField(QStringLiteral("sectionProfile"), QStringLiteral("Profile"), QStringLiteral("EnumChoice"), QStringLiteral("Round")),
            pField(QStringLiteral("sectionWidthMm"), QStringLiteral("Width"), QStringLiteral("LengthMm"), 40.0),
            pField(QStringLiteral("sectionHeightMm"), QStringLiteral("Height"), QStringLiteral("LengthMm"), 40.0),
            pField(QStringLiteral("wallThicknessMm"), QStringLiteral("Wall"), QStringLiteral("LengthMm"), 2.5),
            pField(QStringLiteral("jointMode"), QStringLiteral("Corner Joint"), QStringLiteral("EnumChoice"), QStringLiteral("Miter"))
        }),
        opObj(QStringLiteral("tube.tab_and_slot"), QStringLiteral("Tab & Slot"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("plateBodyId"), QStringLiteral("Plate Body"), QStringLiteral("ObjectIdRef"), QStringLiteral("B1")),
            pField(QStringLiteral("receiverTubeId"), QStringLiteral("Receiver Tube"), QStringLiteral("ObjectIdRef"), QStringLiteral("T1")),
            pField(QStringLiteral("tabCount"), QStringLiteral("Tab Count"), QStringLiteral("Integer"), 2),
            pField(QStringLiteral("tabWidthMm"), QStringLiteral("Tab Width"), QStringLiteral("LengthMm"), 18.0),
            pField(QStringLiteral("tabDepthMm"), QStringLiteral("Tab Depth"), QStringLiteral("LengthMm"), 3.0),
            pField(QStringLiteral("fitClearanceMm"), QStringLiteral("Clearance"), QStringLiteral("LengthMm"), 0.10)
        }),
        opObj(QStringLiteral("tube.welding_jig"), QStringLiteral("3D-Print Welding Jig"), QStringLiteral("TubeFrame"), QJsonArray{
            pField(QStringLiteral("tubeAId"), QStringLiteral("Tube A"), QStringLiteral("ObjectIdRef"), QStringLiteral("T1")),
            pField(QStringLiteral("tubeBId"), QStringLiteral("Tube B"), QStringLiteral("ObjectIdRef"), QStringLiteral("T2")),
            pField(QStringLiteral("armLengthMm"), QStringLiteral("Arm Length"), QStringLiteral("LengthMm"), 40.0),
            pField(QStringLiteral("wallThicknessMm"), QStringLiteral("Wall"), QStringLiteral("LengthMm"), 8.0),
            pField(QStringLiteral("fdmClearanceMm"), QStringLiteral("FDM Clearance"), QStringLiteral("LengthMm"), 0.30),
            pField(QStringLiteral("avoidAdjacentSolids"), QStringLiteral("Avoid Gussets"), QStringLiteral("Boolean"), true)
        })
    };
}

QJsonObject measureResultToJson(const Model::MeasureResult& r)
{
    QJsonObject o{
        {QStringLiteral("valid"), r.valid},
        {QStringLiteral("isPair"), r.isPair},
        {QStringLiteral("entity1Label"), r.entity1Label},
        {QStringLiteral("entity2Label"), r.entity2Label},
        {QStringLiteral("displayedDistanceMm"), round4(r.displayedDistanceMm)},
        {QStringLiteral("minDistanceMm"), round4(r.minDistanceMm)},
        {QStringLiteral("point1World"), vec3Arr(r.point1World)},
        {QStringLiteral("point2World"), vec3Arr(r.point2World)},
        {QStringLiteral("deltaMm"), vec3Arr(r.deltaMm)},
        {QStringLiteral("normalOrAxisWorld"), vec3Arr(r.normalOrAxisWorld)},
        {QStringLiteral("summary"), r.formatStatusBarSummary()}
    };
    if (r.hasLength) o[QStringLiteral("lengthMm")] = round4(r.lengthMm);
    if (r.hasDiameter) {
        o[QStringLiteral("diameterMm")] = round4(r.diameterMm);
        o[QStringLiteral("radiusMm")] = round4(r.radiusMm);
    }
    if (r.hasArea) {
        o[QStringLiteral("areaMm2")] = round4(r.areaMm2);
        o[QStringLiteral("perimeterMm")] = round4(r.perimeterMm);
    }
    if (r.hasCenterToCenter) {
        o[QStringLiteral("centerToCenterMm")] = round4(r.centerToCenterMm);
        o[QStringLiteral("maxExtentMm")] = round4(r.maxExtentMm);
    }
    if (r.hasParallelPlaneDist) o[QStringLiteral("parallelPlaneDistMm")] = round4(r.parallelPlaneDistMm);
    if (r.hasAngle) {
        o[QStringLiteral("angleDeg")] = round4(r.angleDeg);
        o[QStringLiteral("supplementaryAngleDeg")] = round4(r.supplementaryAngleDeg);
    }
    return o;
}

QJsonObject executeCadMeasureRpc(const CadWorkspaceDocument& ws,
                                 const QJsonObject& params,
                                 int* outRpcErrorCode,
                                 QString* outAppErrorCode,
                                 QString* outErrorMsg)
{
    const QJsonValue valA = params.contains(QStringLiteral("entityA"))
        ? params.value(QStringLiteral("entityA")) : params.value(QStringLiteral("entity1"));
    const QJsonValue valB = params.contains(QStringLiteral("entityB"))
        ? params.value(QStringLiteral("entityB")) : params.value(QStringLiteral("entity2"));
    if (valA.isUndefined() || valA.isNull()) {
        if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("cad.measure requires 'entityA'.");
        return {};
    }

    const QString dmStr = params.value(QStringLiteral("distanceMode")).toString(QStringLiteral("MinClearance"));
    Model::MeasureDistanceMode dMode = Model::MeasureDistanceMode::MinClearance;
    if (dmStr.compare(QLatin1String("CenterToCenter"), Qt::CaseInsensitive) == 0) dMode = Model::MeasureDistanceMode::CenterToCenter;
    else if (dmStr.compare(QLatin1String("MaxExtent"), Qt::CaseInsensitive) == 0) dMode = Model::MeasureDistanceMode::MaxExtent;

    std::vector<EntityShapeLookup> lookups;
    const BRepTopologyReport topo = BRepTopologyExtractor::extractWithShapeLookup(ws, lookups);

    const bool aIsStl = isStlHandle(valA);
    const bool bIsStl = !valB.isUndefined() && !valB.isNull() && isStlHandle(valB);

    if (aIsStl || bIsStl) {
        if (!ws.rawScanMesh() || ws.rawScanMesh()->empty() || !ws.scanBvh() || ws.scanBvh()->empty()) {
            if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_NO_STL_SCAN");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_NO_STL_SCAN: No STL scan loaded in workspace.");
            return {};
        }
        const QJsonValue& nonStlVal = aIsStl ? valB : valA;
        if (nonStlVal.isUndefined() || nonStlVal.isNull() || (aIsStl && bIsStl)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("cad.measure with STL requires one CAD/Tube/Point entity.");
            return {};
        }
        Model::MeasureEntity cadEnt;
        QString err;
        if (!resolveMeasureEntity(ws, topo, lookups, nonStlVal, cadEnt, &err)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }
        std::vector<Eigen::Vector3d> samples;
        if (!cadEnt.shape.IsNull()) sampleShapeWorldPoints(cadEnt.shape, samples);
        else samples.push_back(cadEnt.anchorPointWorld);

        Scan::QueryFilter qf;
        if (ws.scanState().cropActive && ws.scanState().cropBox.valid) qf.cropBox = &ws.scanState().cropBox;
        if (!ws.scanState().hiddenTriangleFlags.empty()) qf.hiddenFlags = &ws.scanState().hiddenTriangleFlags;
        const auto& xf = ws.scanState().transform;

        double bestDist = std::numeric_limits<double>::infinity();
        Eigen::Vector3d bestP1 = Eigen::Vector3d::Zero(), bestP2 = Eigen::Vector3d::Zero(), bestN = Eigen::Vector3d::UnitZ();
        bool anyHit = false;
        for (const auto& pw : samples) {
            Scan::ClosestPointHit hit;
            if (ws.scanBvh()->closestPoint(xf.worldToRaw(pw), hit, std::numeric_limits<double>::infinity(), &qf)) {
                const Eigen::Vector3d hitW = xf.rawToWorld(hit.position);
                const double d = (hitW - pw).norm();
                if (d < bestDist) {
                    bestDist = d; bestP1 = pw; bestP2 = hitW;
                    bestN = xf.rawNormalToWorld(hit.normal);
                    anyHit = true;
                }
            }
        }
        if (!anyHit) {
            if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_NO_STL_IN_CROP");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_NO_STL_IN_CROP: No visible STL triangles in active crop box.");
            return {};
        }
        Model::MeasureResult res;
        res.valid = true; res.isPair = true; res.distanceMode = dMode;
        res.entity1Label = aIsStl ? QStringLiteral("STL") : cadEnt.label;
        res.entity2Label = aIsStl ? cadEnt.label : QStringLiteral("STL");
        res.minDistanceMm = bestDist; res.maxExtentMm = bestDist; res.displayedDistanceMm = bestDist;
        res.point1World = aIsStl ? bestP2 : bestP1;
        res.point2World = aIsStl ? bestP1 : bestP2;
        res.deltaMm = res.point2World - res.point1World;
        res.normalOrAxisWorld = bestN;
        return measureResultToJson(res);
    }

    Model::MeasureEntity entA;
    QString err;
    if (!resolveMeasureEntity(ws, topo, lookups, valA, entA, &err)) {
        if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
        if (outErrorMsg) *outErrorMsg = err;
        return {};
    }
    if (valB.isUndefined() || valB.isNull()) {
        Model::MeasureResult sr = Model::UniversalMeasureEngine::measureSingle(entA);
        if (entA.kind == Model::MeasureEntityKind::TubeMember && entA.lengthMm > 0.0) {
            sr.hasLength = true; sr.lengthMm = entA.lengthMm;
            sr.hasDiameter = (entA.radiusMm > 0.0); sr.radiusMm = entA.radiusMm; sr.diameterMm = 2.0 * entA.radiusMm;
            sr.displayedDistanceMm = sr.lengthMm;
        }
        return measureResultToJson(sr);
    }

    Model::MeasureEntity entB;
    if (!resolveMeasureEntity(ws, topo, lookups, valB, entB, &err)) {
        if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
        if (outErrorMsg) *outErrorMsg = err;
        return {};
    }
    return measureResultToJson(Model::UniversalMeasureEngine::measurePair(entA, entB, dMode));
}

QJsonObject dispatchSandboxCadToolRpc(
    const CadWorkspaceDocument& ws,
    const QString& method,
    const QJsonObject& params,
    bool hostFsRestricted,
    const std::function<bool(const QString&, QString*)>& hostPathValidator,
    const std::function<QString(const QString&)>& hostPathResolver,
    std::uint64_t rpcRequestId,
    QByteArray* outPendingBinary,
    bool* outHandled,
    int* outRpcErrorCode,
    QString* outAppErrorCode,
    QString* outErrorMsg)
{
    if (outHandled) *outHandled = true;
    if (method == QLatin1String("cad.measure")) {
        return executeCadMeasureRpc(ws, params, outRpcErrorCode, outAppErrorCode, outErrorMsg);
    }
    if (method == QLatin1String("cad.cut_list_bom")) {
        return executeCadCutListBomRpc(ws, params);
    }
    if (method == QLatin1String("cad.export_shop_pack")) {
        return executeCadExportShopPackRpc(
            ws, params, hostFsRestricted, hostPathValidator, hostPathResolver,
            rpcRequestId, outPendingBinary, outRpcErrorCode, outAppErrorCode, outErrorMsg);
    }
    if (method == QLatin1String("cad.sheet_dfm")) {
        return executeCadSheetDfmRpc(ws, params, outRpcErrorCode, outAppErrorCode, outErrorMsg);
    }
    if (method == QLatin1String("cad.sheet_bend_table")) {
        return executeCadSheetBendTableRpc(ws, params, outRpcErrorCode, outAppErrorCode, outErrorMsg);
    }
    if (method == QLatin1String("cad.export_sheet_dxf")) {
        return executeCadExportSheetDxfRpc(
            ws, params, hostFsRestricted, hostPathValidator, hostPathResolver,
            rpcRequestId, outPendingBinary, outRpcErrorCode, outAppErrorCode, outErrorMsg);
    }
    if (outHandled) *outHandled = false;
    return {};
}

} // namespace TubeCAD::Workspace::detail
