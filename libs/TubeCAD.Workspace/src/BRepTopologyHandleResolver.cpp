// libs/TubeCAD.Workspace/src/BRepTopologyHandleResolver.cpp
// Layer 2 JSON Serialization & Lossless Bidirectional Handle <-> TopoRef v2 Binding (AD-02, ZERO VTK/QtGui).
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include "BRepHandleResolverV2Ops.h"

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <QJsonArray>

#include <cmath>

namespace TubeCAD::Workspace {

namespace {

constexpr double kPi = 3.14159265358979323846;

QJsonArray vec3Json(const Eigen::Vector3d& v)
{
    return QJsonArray{
        std::round(v.x() * 1e4) / 1e4,
        std::round(v.y() * 1e4) / 1e4,
        std::round(v.z() * 1e4) / 1e4
    };
}

QString convexityToString(Model::DihedralConvexity c)
{
    switch (c) {
        case Model::DihedralConvexity::Convex:  return QStringLiteral("Convex");
        case Model::DihedralConvexity::Concave: return QStringLiteral("Concave");
        case Model::DihedralConvexity::Smooth:  return QStringLiteral("Smooth");
        default:                                return QStringLiteral("Unknown");
    }
}

bool isBodyObjectRefKey(const QString& k)
{
    return k == QLatin1String("baseFeatureId") ||
           k == QLatin1String("targetBodyId") ||
           k == QLatin1String("mergeTargetFeatureId") ||
           k == QLatin1String("firstShapeId") ||
           k == QLatin1String("secondShapeId");
}

bool bagNeedsTargetBodyInference(const Model::ParamBag& bag)
{
    if (bag.contains(QStringLiteral("edgeRefs")) && bag.objectRefOr(QStringLiteral("baseFeatureId"), -1) <= 0) {
        return true;
    }
    if ((bag.contains(QStringLiteral("faceRef")) || bag.contains(QStringLiteral("openFaceRefs"))) &&
        bag.objectRefOr(QStringLiteral("targetBodyId"), -1) <= 0) {
        return true;
    }
    return false;
}

bool bagHasUnresolvedHandles(const Model::ParamBag& bag)
{
    for (const auto& [k, pv] : bag.entries()) {
        if (pv.kind == Model::ParamKind::ObjectIdRef && pv.intVal <= 0 && !pv.stringVal.isEmpty()) return true;
        if (pv.kind == Model::ParamKind::TopoRefSlot && !pv.topoRef.isValidRef() && !pv.stringVal.isEmpty()) return true;
        if (pv.kind == Model::ParamKind::TopoRefList && !pv.stringList.isEmpty()) return true;
    }
    return bagNeedsTargetBodyInference(bag);
}

bool txHasUnresolvedHandles(const Model::CadTransaction& tx)
{
    for (const auto& op : tx.ops) {
        if (const auto* c = std::get_if<Model::CreateFeatureOp>(&op)) {
            if (bagHasUnresolvedHandles(c->params) || detail::bagHasUnresolvedHandlesV2(c->params, false)) return true;
        } else if (const auto* u = std::get_if<Model::UpdateFeatureParamsOp>(&op)) {
            if (bagHasUnresolvedHandles(u->beforeParams) || bagHasUnresolvedHandles(u->afterParams) ||
                detail::bagHasUnresolvedHandlesV2(u->beforeParams, false) || detail::bagHasUnresolvedHandlesV2(u->afterParams, false)) {
                return true;
            }
        } else if (const auto* cs = std::get_if<Model::CreateSketchOp>(&op)) {
            if (!cs->hostFaceHandle.trimmed().isEmpty() && !cs->hostFaceRef.isValidRef()) return true;
        } else if (const auto* wd = std::get_if<Model::WorkspaceDomainOp>(&op)) {
            if (detail::bagHasUnresolvedHandlesV2(wd->params, true)) return true;
        }
    }
    return false;
}

int lookupOwnerFeatureIdForBodyId(const BRepTopologyReport& topoReport, int bodyId)
{
    if (bodyId <= 0) return -1;
    for (const auto& ent : topoReport.entities) {
        if (!ent.isTubeMember && ent.objectId == bodyId && ent.ownerFeatureId > 0) {
            return ent.ownerFeatureId;
        }
    }
    return -1;
}

} // namespace

QJsonObject BRepFaceNode::toJson(int detailLevel) const
{
    QJsonObject o{
        {QStringLiteral("id"), id},
        {QStringLiteral("surf"), surfType},
        {QStringLiteral("normal"), vec3Json(normalOrAxis)},
        {QStringLiteral("areaMm2"), std::round(areaMm2 * 100.0) / 100.0},
        {QStringLiteral("role"), role}
    };
    if (radiusMm > 1e-6) o[QStringLiteral("radiusMm")] = std::round(radiusMm * 1e4) / 1e4;
    if (innerLoops > 0) o[QStringLiteral("innerLoops")] = innerLoops;
    if (sketchEntityId >= 0) o[QStringLiteral("fromSketchEnt")] = QStringLiteral("Ent_%1").arg(sketchEntityId);
    if (detailLevel >= 1) {
        o[QStringLiteral("centroidMm")] = vec3Json(centroidMm);
    }
    if (detailLevel >= 2) {
        o[QStringLiteral("samplePointMm")] = vec3Json(samplePointMm);
    }
    return o;
}

QJsonObject BRepEdgeNode::toJson(int detailLevel) const
{
    QJsonArray adjArr;
    for (const QString& fh : adjacentFaceIds) adjArr.append(fh);

    QJsonObject o{
        {QStringLiteral("id"), id},
        {QStringLiteral("curve"), curveType},
        {QStringLiteral("lenMm"), std::round(lengthMm * 100.0) / 100.0},
        {QStringLiteral("convexity"), convexityToString(convexity)},
        {QStringLiteral("dihedralDeg"), std::round(dihedralDeg * 10.0) / 10.0},
        {QStringLiteral("faces"), adjArr}
    };
    if (radiusMm > 1e-6) o[QStringLiteral("radiusMm")] = std::round(radiusMm * 1e4) / 1e4;
    if (isClosed) o[QStringLiteral("closed")] = true;
    if (detailLevel >= 1) {
        o[QStringLiteral("axis")] = vec3Json(tangentOrAxis);
        o[QStringLiteral("centroidMm")] = vec3Json(centroidMm);
    }
    if (detailLevel >= 2) {
        o[QStringLiteral("normalAngleDeg")] = std::round(normalAngleDeg * 10.0) / 10.0;
        o[QStringLiteral("samplePointMm")] = vec3Json(samplePointMm);
    }
    return o;
}

QJsonObject BodyWingedGraph::toJson(int detailLevel) const
{
    int convexCnt = 0, concaveCnt = 0, smoothCnt = 0;
    for (const auto& e : edges) {
        if (e.convexity == Model::DihedralConvexity::Convex) ++convexCnt;
        else if (e.convexity == Model::DihedralConvexity::Concave) ++concaveCnt;
        else if (e.convexity == Model::DihedralConvexity::Smooth) ++smoothCnt;
    }

    QJsonObject o{
        {QStringLiteral("name"), name},
        {QStringLiteral("isTubeMember"), isTubeMember},
        {QStringLiteral("volumeMm3"), std::round(volumeMm3 * 100.0) / 100.0},
        {QStringLiteral("faceCount"), static_cast<int>(faces.size())},
        {QStringLiteral("edgeCount"), static_cast<int>(edges.size())},
        {QStringLiteral("convexEdges"), convexCnt},
        {QStringLiteral("concaveEdges"), concaveCnt},
        {QStringLiteral("smoothEdges"), smoothCnt}
    };

    if (detailLevel >= 1) {
        QJsonArray fArr, eArr;
        for (const auto& f : faces) fArr.append(f.toJson(detailLevel));
        for (const auto& e : edges) eArr.append(e.toJson(detailLevel));
        o[QStringLiteral("faces")] = fArr;
        o[QStringLiteral("edges")] = eArr;
    }
    if (detailLevel >= 2) {
        o[QStringLiteral("centerOfMassMm")] = vec3Json(centerOfMassMm);
    }
    return o;
}

std::optional<Model::TopoRef> BRepTopologyReport::lookupTopoRef(const QString& handle) const
{
    auto it = handleToTopoRef.find(handle.trimmed());
    if (it == handleToTopoRef.end()) return std::nullopt;
    return it->second;
}

const BodyWingedGraph* BRepTopologyReport::findEntity(const QString& handle) const
{
    for (const auto& e : entities) {
        if (e.handle == handle) return &e;
    }
    return nullptr;
}

QString BRepTopologyReport::lookupHandle(const Model::TopoRef& ref, const CadWorkspaceDocument& ws) const
{
    if (!ref.isValidRef()) return {};
    const bool wantTube = (ref.bodyId < 0);
    const int wantObjId = std::abs(ref.bodyId);
    const BodyWingedGraph* ent = nullptr;
    for (const auto& cand : entities) {
        if (cand.isTubeMember == wantTube && cand.objectId == wantObjId) {
            ent = &cand;
            break;
        }
    }
    if (!ent) return {};

    TopoDS_Shape ownerShape;
    const Model::FeatureShapeHistory* hist = nullptr;
    if (ref.bodyId < 0) {
        if (const auto* tm = ws.tubeAssembly().member(-ref.bodyId)) {
            ownerShape = tm->activeShape();
            hist = &tm->activeShapeHistory();
        }
    } else {
        if (const auto* br = ws.partDocument().bodyRegistry().findBody(ref.bodyId)) {
            ownerShape = br->shape;
            const int fid = (br->lastFeatureId >= 0) ? br->lastFeatureId : br->sourceFeatureId;
            if (const auto* f = ws.partDocument().feature(fid)) {
                hist = f->shapeHistory();
                if (!f->shape().IsNull()) ownerShape = f->shape();
            }
        }
    }
    if (ownerShape.IsNull()) return {};

    if (ref.role == Model::TopoRole::GenericEdge) {
        const auto res = Model::SolidEdgeSelector::resolveEdge(ref, ownerShape, hist);
        if (!res.isValid()) return {};
        GProp_GProps lp;
        BRepGProp::LinearProperties(res.shape, lp);
        const gp_Pnt c = lp.CentreOfMass();
        Eigen::Vector3d targetC(c.X(), c.Y(), c.Z());
        Eigen::Vector3d targetTan = Eigen::Vector3d::Zero();
        BRepAdaptor_Curve crv(TopoDS::Edge(res.shape));
        if (crv.GetType() == GeomAbs_Line) {
            const gp_Dir d = crv.Line().Direction();
            targetTan = Eigen::Vector3d(d.X(), d.Y(), d.Z()).normalized();
        } else if (crv.GetType() == GeomAbs_Circle) {
            const gp_Dir ax = crv.Circle().Axis().Direction();
            targetTan = Eigen::Vector3d(ax.X(), ax.Y(), ax.Z()).normalized();
            if (std::abs((crv.LastParameter() - crv.FirstParameter()) - 2.0 * kPi) <= 1e-3) {
                const gp_Pnt loc = crv.Circle().Location();
                targetC = Eigen::Vector3d(loc.X(), loc.Y(), loc.Z());
            }
        }
        const double targetLen = lp.Mass();
        QString bestId;
        double bestErr = 1e9;
        for (const auto& en : ent->edges) {
            double dirPen = 0.0;
            if (targetTan.squaredNorm() > 0.5 && en.tangentOrAxis.squaredNorm() > 0.5) {
                dirPen = (1.0 - std::abs(en.tangentOrAxis.normalized().dot(targetTan))) * 2.0;
            }
            const double err = (en.centroidMm - targetC).norm() + std::abs(en.lengthMm - targetLen) + dirPen;
            if (err < bestErr) { bestErr = err; bestId = en.id; }
        }
        return (bestErr <= 2e-2) ? bestId : QString();
    }

    const auto res = Model::TopoRefResolver::resolveFace(ref, ownerShape, -1, hist);
    if (!res.isValid()) return {};
    GProp_GProps sp;
    BRepGProp::SurfaceProperties(res.shape, sp);
    const gp_Pnt c = sp.CentreOfMass();
    const Eigen::Vector3d targetC(c.X(), c.Y(), c.Z());
    const double targetArea = sp.Mass();
    Eigen::Vector3d targetN = Eigen::Vector3d::Zero();
    try {
        const TopoDS_Face rf = TopoDS::Face(res.shape);
        BRepAdaptor_Surface surf(rf);
        if (surf.GetType() == GeomAbs_Plane) {
            gp_Dir d = surf.Plane().Axis().Direction();
            if (rf.Orientation() == TopAbs_REVERSED) d.Reverse();
            targetN = Eigen::Vector3d(d.X(), d.Y(), d.Z()).normalized();
        }
    } catch (...) {
    }
    QString bestId;
    double bestErr = 1e9;
    for (const auto& fn : ent->faces) {
        double nPen = 0.0;
        if (targetN.squaredNorm() > 0.5 && fn.normalOrAxis.squaredNorm() > 0.5) {
            nPen = (1.0 - std::clamp(fn.normalOrAxis.normalized().dot(targetN), -1.0, 1.0)) * 2.0;
        }
        const double rolePen = (ref.role != Model::TopoRole::GenericFace && fn.topoRef.role != ref.role) ? 1.0 : 0.0;
        const double err = (fn.centroidMm - targetC).norm() + std::abs(fn.areaMm2 - targetArea) * 1e-2 + nPen + rolePen;
        if (err < bestErr) { bestErr = err; bestId = fn.id; }
    }
    return (bestErr <= 5e-2) ? bestId : QString();
}

QJsonObject BRepTopologyReport::toJson(int detailLevel) const
{
    QJsonObject o;
    for (const auto& ent : entities) {
        o[ent.handle] = ent.toJson(detailLevel);
    }
    return o;
}

bool BRepTopologyExtractor::resolveParamBagHandles(Model::ParamBag& bag,
                                                   const BRepTopologyReport& topoReport,
                                                   QString* errorOut)
{
    if (!bagHasUnresolvedHandles(bag)) return true;

    auto resolveBodyHandleToFeatureId = [&](const QString& rawHandle, int& outFeatId) -> bool {
        const QString h = rawHandle.trimmed();
        const int dotIdx = h.indexOf(QLatin1Char('.'));
        const QString bodyH = (dotIdx > 0) ? h.left(dotIdx) : h;
        const BodyWingedGraph* ent = topoReport.findEntity(bodyH);
        if (!ent || ent->isTubeMember || ent->ownerFeatureId <= 0) {
            if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown SolidBody handle '%1'.").arg(rawHandle);
            return false;
        }
        outFeatId = ent->ownerFeatureId;
        return true;
    };

    std::vector<std::pair<QString, Model::ParamValue>> updates;
    for (const auto& [key, pv] : bag.entries()) {
        if (pv.kind == Model::ParamKind::ObjectIdRef && pv.intVal <= 0 && !pv.stringVal.isEmpty()) {
            int fid = -1;
            if (!resolveBodyHandleToFeatureId(pv.stringVal, fid)) return false;
            updates.emplace_back(key, Model::ParamValue::fromObjectRef(fid));
        } else if (pv.kind == Model::ParamKind::TopoRefSlot && !pv.topoRef.isValidRef() && !pv.stringVal.isEmpty()) {
            if (isBodyObjectRefKey(key) && !pv.stringVal.contains(QLatin1Char('.'))) {
                int fid = -1;
                if (!resolveBodyHandleToFeatureId(pv.stringVal, fid)) return false;
                updates.emplace_back(key, Model::ParamValue::fromObjectRef(fid));
                continue;
            }
            const auto found = topoReport.lookupTopoRef(pv.stringVal);
            if (!found.has_value()) {
                if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown TopoRef handle '%1'.").arg(pv.stringVal);
                return false;
            }
            updates.emplace_back(key, Model::ParamValue::fromTopoRef(*found));
        } else if (pv.kind == Model::ParamKind::TopoRefList && !pv.stringList.isEmpty()) {
            std::vector<Model::TopoRef> resolved = pv.topoRefList;
            for (const QString& h : pv.stringList) {
                const auto found = topoReport.lookupTopoRef(h);
                if (!found.has_value()) {
                    if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown TopoRef handle '%1'.").arg(h);
                    return false;
                }
                resolved.push_back(*found);
            }
            updates.emplace_back(key, Model::ParamValue::fromTopoRefList(std::move(resolved)));
        }
    }
    for (auto& [k, v] : updates) bag.set(k, std::move(v));

    // Auto-populate omitted baseFeatureId / targetBodyId from resolved TopoRefs (enables pure handle-only AI ops!)
    if (bag.contains(QStringLiteral("edgeRefs")) && bag.objectRefOr(QStringLiteral("baseFeatureId"), -1) <= 0) {
        const auto refs = bag.topoRefListOr(QStringLiteral("edgeRefs"));
        if (!refs.empty()) {
            const int fid = lookupOwnerFeatureIdForBodyId(topoReport, refs.front().bodyId);
            const int resolvedFid = (fid > 0) ? fid : refs.front().creatorFeatureId;
            if (resolvedFid > 0) bag.setObjectRef(QStringLiteral("baseFeatureId"), resolvedFid);
        }
    }
    if (bag.contains(QStringLiteral("faceRef"))) {
        const auto fref = bag.topoRefOr(QStringLiteral("faceRef"));
        if (fref.isValidRef()) {
            if (bag.objectRefOr(QStringLiteral("targetBodyId"), -1) <= 0) {
                const int fid = lookupOwnerFeatureIdForBodyId(topoReport, fref.bodyId);
                const int resolvedFid = (fid > 0) ? fid : fref.creatorFeatureId;
                if (resolvedFid > 0) bag.setObjectRef(QStringLiteral("targetBodyId"), resolvedFid);
            }
            if (!bag.contains(QStringLiteral("faceIndex"))) {
                bag.setInt(QStringLiteral("faceIndex"), -1);
            }
        }
    }
    if (bag.contains(QStringLiteral("openFaceRefs")) && bag.objectRefOr(QStringLiteral("targetBodyId"), -1) <= 0) {
        const auto refs = bag.topoRefListOr(QStringLiteral("openFaceRefs"));
        if (!refs.empty()) {
            const int fid = lookupOwnerFeatureIdForBodyId(topoReport, refs.front().bodyId);
            const int resolvedFid = (fid > 0) ? fid : refs.front().creatorFeatureId;
            if (resolvedFid > 0) bag.setObjectRef(QStringLiteral("targetBodyId"), resolvedFid);
        }
    }
    return true;
}

bool BRepTopologyExtractor::resolveTransactionHandles(Model::CadTransaction& tx,
                                                      const CadWorkspaceDocument& ws,
                                                      QString* errorOut)
{
    if (!txHasUnresolvedHandles(tx)) return true;

    auto resolveCreateSketchHandle = [&](Model::CreateSketchOp& cs, const BRepTopologyReport& topo) -> bool {
        const QString trimmedHandle = cs.hostFaceHandle.trimmed();
        if (trimmedHandle.isEmpty() || cs.hostFaceRef.isValidRef()) return true;
        const auto found = topo.lookupTopoRef(trimmedHandle);
        if (!found.has_value()) {
            if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown hostFaceHandle '%1'.").arg(cs.hostFaceHandle);
            return false;
        }
        cs.hostFaceRef = *found;
        if (cs.hostFeatureId <= 0) {
            const int fid = lookupOwnerFeatureIdForBodyId(topo, found->bodyId);
            cs.hostFeatureId = (fid > 0) ? fid : found->creatorFeatureId;
        }
        const bool isDefaultOriginPlane =
            std::abs(cs.plane.origin().x()) <= 1e-9 &&
            std::abs(cs.plane.origin().y()) <= 1e-9 &&
            std::abs(cs.plane.origin().z()) <= 1e-9 &&
            std::abs(cs.plane.normal().z() - 1.0) <= 1e-6;
        if (isDefaultOriginPlane) {
            for (const auto& ent : topo.entities) {
                for (const auto& fn : ent.faces) {
                    if (fn.id.compare(trimmedHandle, Qt::CaseInsensitive) == 0 && fn.normalOrAxis.norm() > 1e-9) {
                        const Eigen::Vector3d nFace = fn.normalOrAxis.normalized();
                        const Eigen::Vector3d nEff = cs.flipNormal ? -nFace : nFace;
                        const gp_Pln gpDefault(gp_Pnt(fn.centroidMm.x(), fn.centroidMm.y(), fn.centroidMm.z()),
                                               gp_Dir(nFace.x(), nFace.y(), nFace.z()));
                        const gp_Dir gpX = gpDefault.XAxis().Direction();
                        const Eigen::Vector3d uEff = cs.flipNormal
                            ? Eigen::Vector3d(-gpX.X(), -gpX.Y(), -gpX.Z())
                            : Eigen::Vector3d(gpX.X(), gpX.Y(), gpX.Z());
                        cs.plane = Model::SketchHostSupportOps::transportPlaneFrame(
                            Geometry::Point3(fn.centroidMm.x(), fn.centroidMm.y(), fn.centroidMm.z()),
                            Geometry::Vector3(nEff.x(), nEff.y(), nEff.z()),
                            {nEff.x(), nEff.y(), nEff.z()},
                            {uEff.x(), uEff.y(), uEff.z()},
                            {0.0, 0.0});
                        return true;
                    }
                }
            }
        }
        return true;
    };

    auto resolveOpInContext = [&](Model::CadOp& op, const BRepTopologyReport& topo,
                                  const CadWorkspaceDocument& curWs,
                                  const std::unordered_map<int, int>* symMap) -> bool {
        if (auto* c = std::get_if<Model::CreateFeatureOp>(&op)) {
            return detail::resolveParamBagV2PrePass(c->params, topo, curWs, false, errorOut, symMap) &&
                   resolveParamBagHandles(c->params, topo, errorOut) &&
                   detail::resolveParamBagV2PostPass(c->params, topo, curWs, errorOut);
        }
        if (auto* u = std::get_if<Model::UpdateFeatureParamsOp>(&op)) {
            return detail::resolveParamBagV2PrePass(u->beforeParams, topo, curWs, false, errorOut, symMap) &&
                   resolveParamBagHandles(u->beforeParams, topo, errorOut) &&
                   detail::resolveParamBagV2PostPass(u->beforeParams, topo, curWs, errorOut) &&
                   detail::resolveParamBagV2PrePass(u->afterParams, topo, curWs, false, errorOut, symMap) &&
                   resolveParamBagHandles(u->afterParams, topo, errorOut) &&
                   detail::resolveParamBagV2PostPass(u->afterParams, topo, curWs, errorOut);
        }
        if (auto* cs = std::get_if<Model::CreateSketchOp>(&op)) {
            return resolveCreateSketchHandle(*cs, topo);
        }
        if (auto* wd = std::get_if<Model::WorkspaceDomainOp>(&op)) {
            return detail::resolveParamBagV2PrePass(wd->params, topo, curWs, true, errorOut, symMap);
        }
        return true;
    };

    if (tx.ops.size() == 1) {
        const BRepTopologyReport topo = extract(ws);
        return resolveOpInContext(tx.ops[0], topo, ws, nullptr);
    }

    auto sim = ws.forkForSinglePreview();
    std::unordered_map<int, int> prefixSymMap;
    Model::CadTransaction simFullTx = tx;
    for (std::size_t idx = 0; idx < simFullTx.ops.size(); ++idx) {
        const BRepTopologyReport topo = extract(*sim);
        if (!resolveOpInContext(tx.ops[idx], topo, *sim, &prefixSymMap)) return false;
        // Re-run prefix 0..idx on fresh fork so symbolic IDs (-101, etc.) resolve consistently across steps
        sim = ws.forkForSinglePreview();
        Model::CadTransaction prefixTx;
        for (std::size_t k = 0; k <= idx; ++k) prefixTx.ops.push_back(tx.ops[k]);
        Model::CadWorkspaceContext ctx = sim->makeContext();
        Model::ExecutedCadTransaction prefixExec;
        if (!Model::CadTransactionExecutor::execute(prefixTx, ctx, prefixExec, errorOut)) return false;
        prefixSymMap = prefixExec.symbolicIdMap();
    }
    return true;
}

} // namespace TubeCAD::Workspace
