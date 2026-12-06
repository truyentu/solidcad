// libs/TubeCAD.Workspace/src/BRepHandleResolverV2Ops.cpp
// Layer 2 AI Co-Pilot v2 Handle Resolution (ObjectIdList, FaceLoop, FullRound, FaceMate, UpToBody, Tube Combine, WorkspaceDomainOp).
#include "BRepHandleResolverV2Ops.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepTools.hxx>
#include <Standard_Failure.hxx>
#include <TopTools_FormatVersion.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <QByteArray>
#include <QStringList>

#include <cmath>
#include <sstream>
#include <unordered_set>

namespace TubeCAD::Workspace::detail {

namespace {

bool parsePrefixedPositiveId(const QString& raw, QLatin1String prefix, int& outId)
{
    const QString s = raw.trimmed();
    if (!s.startsWith(prefix, Qt::CaseInsensitive)) return false;
    bool ok = false;
    const int val = s.mid(prefix.size()).toInt(&ok);
    if (!ok || val <= 0) return false;
    outId = val;
    return true;
}

int resolveSketchHandle(const QString& raw, const Model::PartDocument& doc)
{
    const QString s = raw.trimmed();
    int sid = -1;
    if (parsePrefixedPositiveId(s, QLatin1String("Sketch"), sid) && doc.sketch(sid)) return sid;
    if (parsePrefixedPositiveId(s, QLatin1String("S"), sid) && doc.sketch(sid)) return sid;
    for (const Model::Sketch* sk : doc.sketches()) {
        if (sk && sk->name().compare(s, Qt::CaseInsensitive) == 0) return sk->id();
    }
    return -1;
}

int resolveFeatureHandle(const QString& raw, const Model::PartDocument& doc)
{
    const QString s = raw.trimmed();
    int fid = -1;
    if (parsePrefixedPositiveId(s, QLatin1String("F"), fid) && doc.feature(fid)) return fid;
    for (const Model::IFeature* f : doc.features()) {
        if (f && f->name().compare(s, Qt::CaseInsensitive) == 0) return f->id();
    }
    return -1;
}

const BRepFaceNode* findFaceNodeByHandle(const BRepTopologyReport& topo, const QString& handle, const BodyWingedGraph** outBody = nullptr)
{
    const QString h = handle.trimmed();
    for (const auto& ent : topo.entities) {
        for (const auto& fn : ent.faces) {
            if (fn.id.compare(h, Qt::CaseInsensitive) == 0) {
                if (outBody) *outBody = &ent;
                return &fn;
            }
        }
    }
    return nullptr;
}

const BRepEdgeNode* findEdgeNodeByHandle(const BRepTopologyReport& topo, const QString& handle)
{
    const QString h = handle.trimmed();
    for (const auto& ent : topo.entities) {
        for (const auto& en : ent.edges) {
            if (en.id.compare(h, Qt::CaseInsensitive) == 0) return &en;
        }
    }
    return nullptr;
}

Geometry::Plane makePlaneFromFaceNode(const BRepFaceNode& fn)
{
    const Eigen::Vector3d n = (fn.normalOrAxis.norm() > 1e-9) ? Eigen::Vector3d(fn.normalOrAxis.normalized()) : Eigen::Vector3d::UnitZ();
    const gp_Pln pln(gp_Pnt(fn.centroidMm.x(), fn.centroidMm.y(), fn.centroidMm.z()), gp_Dir(n.x(), n.y(), n.z()));
    const gp_Dir gx = pln.XAxis().Direction();
    return Geometry::Plane(
        Geometry::Point3(fn.centroidMm.x(), fn.centroidMm.y(), fn.centroidMm.z()),
        Geometry::Vector3(n.x(), n.y(), n.z()),
        Geometry::Vector3(gx.X(), gx.Y(), gx.Z()));
}

int lookupOwnerFeatureIdForBodyId(const BRepTopologyReport& topo, int bodyId)
{
    if (bodyId <= 0) return -1;
    for (const auto& ent : topo.entities) {
        if (!ent.isTubeMember && ent.objectId == bodyId && ent.ownerFeatureId > 0) return ent.ownerFeatureId;
    }
    return -1;
}

bool resolveSolidOrTubeShape(const QString& handle,
                             const BRepTopologyReport& topo,
                             const CadWorkspaceDocument& ws,
                             TopoDS_Shape& outShape,
                             int* outTubeId,
                             int* outOwnerFeatId,
                             QString* errorOut)
{
    outShape = TopoDS_Shape();
    if (outTubeId) *outTubeId = -1;
    if (outOwnerFeatId) *outOwnerFeatId = -1;
    const QString h = handle.trimmed();
    int tid = -1;
    if (parsePrefixedPositiveId(h, QLatin1String("T"), tid)) {
        const auto* tm = ws.tubeAssembly().member(tid);
        if (!tm || tm->activeShape().IsNull()) {
            if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown Tube handle '%1'.").arg(handle);
            return false;
        }
        outShape = tm->activeShape();
        if (outTubeId) *outTubeId = tid;
        return true;
    }
    const BodyWingedGraph* ent = topo.findEntity(h);
    if (!ent || ent->isTubeMember || ent->ownerFeatureId <= 0) {
        if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown Body handle '%1'.").arg(handle);
        return false;
    }
    if (const auto* rec = ws.partDocument().bodyRegistry().findBody(ent->objectId); rec && !rec->shape.IsNull()) {
        outShape = rec->shape;
    } else if (const auto* f = ws.partDocument().feature(ent->ownerFeatureId); f && f->hasShape()) {
        outShape = f->shape();
    }
    if (outShape.IsNull()) {
        if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Body '%1' has empty shape.").arg(handle);
        return false;
    }
    if (outOwnerFeatId) *outOwnerFeatId = ent->ownerFeatureId;
    return true;
}

} // namespace

bool encodeShapeToInlineBrepZ(const TopoDS_Shape& shape, QString& outBase64)
{
    outBase64.clear();
    if (shape.IsNull()) return false;
    try {
        std::ostringstream oss(std::ios::binary);
        BRepTools::Write(shape, oss, Standard_False, Standard_False, TopTools_FormatVersion_CURRENT);
        const std::string brep = oss.str();
        if (brep.empty()) return false;
        const QByteArray comp = qCompress(QByteArray::fromRawData(brep.data(), static_cast<qsizetype>(brep.size())), 6);
        if (comp.isEmpty()) return false;
        outBase64 = QString::fromLatin1(comp.toBase64());
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool bagHasUnresolvedHandlesV2(const Model::ParamBag& bag, bool isWorkspaceDomainOp)
{
    for (const auto& [k, pv] : bag.entries()) {
        if (pv.kind == Model::ParamKind::ObjectIdList && !pv.stringList.isEmpty()) return true;
        if (isWorkspaceDomainOp && pv.kind == Model::ParamKind::ObjectIdRef && pv.intVal <= 0 && !pv.stringVal.isEmpty()) {
            return true;
        }
    }
    if (isWorkspaceDomainOp) {
        for (const char* k : {"plateBodyId", "receiverBodyId", "sketchId"}) {
            if (const auto* pv = bag.find(QLatin1String(k))) {
                if (pv->kind == Model::ParamKind::String && !pv->stringVal.trimmed().isEmpty()) return true;
                if (pv->kind == Model::ParamKind::ObjectIdRef && pv->intVal <= 0 && !pv->stringVal.isEmpty()) return true;
            }
        }
        return false;
    }
    auto hasStrOrList = [&](const char* k) -> bool {
        const auto* pv = bag.find(QLatin1String(k));
        if (!pv) return false;
        return !pv->stringVal.trimmed().isEmpty() || !pv->stringList.isEmpty();
    };
    if (hasStrOrList("faceLoopRefs") || hasStrOrList("upToBodyHandle") ||
        hasStrOrList("externalToolHandles") || hasStrOrList("fromFaceRef") ||
        hasStrOrList("toFaceRef") || hasStrOrList("mirrorFaceRef") ||
        hasStrOrList("axisTopoRef")) {
        return true;
    }
    if (bag.contains(QStringLiteral("upToBodyTubeId")) && bag.stringOr(QStringLiteral("upToBodyBrepZ")).isEmpty()) {
        return true;
    }
    if (!bag.objectListOr(QStringLiteral("externalTubeMemberIds")).empty() &&
        bag.stringOr(QStringLiteral("externalToolBrepsZ")).isEmpty()) {
        return true;
    }
    if (bag.contains(QStringLiteral("fullRoundFaceRefs")) && bag.objectRefOr(QStringLiteral("baseFeatureId"), -1) <= 0) {
        return true;
    }
    if (bag.stringOr(QStringLiteral("scope")) == QLatin1String("Features") &&
        bag.objectRefOr(QStringLiteral("targetBodyId"), -1) <= 0) {
        return true;
    }
    return false;
}

bool resolveParamBagV2PrePass(Model::ParamBag& bag,
                              const BRepTopologyReport& topoReport,
                              const CadWorkspaceDocument& ws,
                              bool isWorkspaceDomainOp,
                              QString* errorOut,
                              const std::unordered_map<int, int>* symbolicIdMap)
{
    const auto& doc = ws.partDocument();

    if (isWorkspaceDomainOp) {
        // Safely resolve B*/S*/Sketch*/T* references on WorkspaceDomainOps without triggering Solid-only rejection on T*.
        std::vector<std::pair<QString, Model::ParamValue>> updates;
        for (const auto& [key, pv] : bag.entries()) {
            const bool isRefKey = (pv.kind == Model::ParamKind::ObjectIdRef && pv.intVal <= 0 && !pv.stringVal.isEmpty());
            const bool isKnownStrKey = (pv.kind == Model::ParamKind::String &&
                (key == QLatin1String("plateBodyId") || key == QLatin1String("receiverBodyId") || key == QLatin1String("sketchId")));
            if (!isRefKey && !isKnownStrKey) continue;

            const QString h = pv.stringVal.trimmed();
            if (h.isEmpty()) continue;

            int tid = -1;
            if (parsePrefixedPositiveId(h, QLatin1String("T"), tid)) {
                if (key == QLatin1String("receiverBodyId")) {
                    updates.emplace_back(QStringLiteral("receiverTubeId"), Model::ParamValue::fromInt(tid));
                    updates.emplace_back(key, Model::ParamValue::fromObjectRef(-1));
                } else {
                    updates.emplace_back(key, Model::ParamValue::fromObjectRef(tid));
                }
                continue;
            }
            if (key == QLatin1String("sketchId")) {
                const int sid = resolveSketchHandle(h, doc);
                if (sid <= 0) {
                    if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown Sketch handle '%1'.").arg(h);
                    return false;
                }
                updates.emplace_back(key, Model::ParamValue::fromObjectRef(sid));
                continue;
            }
            const BodyWingedGraph* ent = topoReport.findEntity(h);
            if (ent && !ent->isTubeMember && ent->ownerFeatureId > 0) {
                updates.emplace_back(key, Model::ParamValue::fromObjectRef(ent->ownerFeatureId));
                continue;
            }
            const int fid = resolveFeatureHandle(h, doc);
            if (fid > 0) {
                updates.emplace_back(key, Model::ParamValue::fromObjectRef(fid));
                continue;
            }
            if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown handle '%1' on WorkspaceDomainOp.").arg(h);
            return false;
        }
        for (auto& [k, v] : updates) bag.set(k, std::move(v));
        return true;
    }

    // 1. Collect any tube handles passed into Boolean (Combine) secondShapeId / extraToolFeatureIds / externalToolHandles
    QStringList tubeHandlesForBoolean;
    if (const auto* s2 = bag.find(QStringLiteral("secondShapeId"));
        s2 && s2->kind == Model::ParamKind::ObjectIdRef && s2->intVal <= 0 &&
        s2->stringVal.trimmed().startsWith(QLatin1Char('T'), Qt::CaseInsensitive)) {
        tubeHandlesForBoolean.append(s2->stringVal.trimmed());
        bag.setObjectRef(QStringLiteral("secondShapeId"), -1);
    }
    if (const auto* extH = bag.find(QStringLiteral("externalToolHandles"))) {
        for (const QString& h : extH->stringList) {
            if (!h.trimmed().isEmpty()) tubeHandlesForBoolean.append(h.trimmed());
        }
        if (extH->kind == Model::ParamKind::String && !extH->stringVal.trimmed().isEmpty()) {
            for (const QString& h : extH->stringVal.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                tubeHandlesForBoolean.append(h.trimmed());
            }
        }
    }

    // 2. Resolve mixed int/string ObjectIdList handles while preserving exact element order (E1)
    std::vector<std::pair<QString, Model::ParamValue>> listUpdates;
    for (const auto& [key, pv] : bag.entries()) {
        if (pv.kind != Model::ParamKind::ObjectIdList || pv.stringList.isEmpty()) continue;
        const bool isSketchList = (key == QLatin1String("sectionSketchIds") || key == QLatin1String("guideSketchIds"));
        const bool isExtraTools = (key == QLatin1String("extraToolFeatureIds"));
        std::vector<int> resolvedIds;
        resolvedIds.reserve(pv.intList.size());
        for (std::size_t i = 0; i < pv.intList.size(); ++i) {
            const QString h = (static_cast<qsizetype>(i) < pv.stringList.size())
                ? pv.stringList[static_cast<qsizetype>(i)].trimmed() : QString();
            if (h.isEmpty()) {
                resolvedIds.push_back(pv.intList[i]);
                continue;
            }
            if (isExtraTools && h.startsWith(QLatin1Char('T'), Qt::CaseInsensitive)) {
                tubeHandlesForBoolean.append(h);
                continue;
            }
            if (isSketchList) {
                const int sid = resolveSketchHandle(h, doc);
                if (sid <= 0) {
                    if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown Sketch handle '%1'.").arg(h);
                    return false;
                }
                resolvedIds.push_back(sid);
                continue;
            }
            const BodyWingedGraph* ent = topoReport.findEntity(h);
            if (ent && !ent->isTubeMember && ent->ownerFeatureId > 0) {
                resolvedIds.push_back(ent->ownerFeatureId);
                continue;
            }
            const int fid = resolveFeatureHandle(h, doc);
            if (fid > 0) {
                resolvedIds.push_back(fid);
                continue;
            }
            if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown ObjectIdList handle '%1'.").arg(h);
            return false;
        }
        listUpdates.emplace_back(key, Model::ParamValue::fromObjectList(std::move(resolvedIds)));
    }
    for (auto& [k, v] : listUpdates) bag.set(k, std::move(v));

    // 3. Resolve tube tools for Combine (solid.boolean externalToolBrepsZ + externalTubeMemberIds)
    auto mapSymId = [&](int rawId) -> int {
        if (symbolicIdMap && rawId <= -100) {
            if (auto it = symbolicIdMap->find(rawId); it != symbolicIdMap->end()) return it->second;
        }
        return rawId;
    };
    if (bag.stringOr(QStringLiteral("externalToolBrepsZ")).isEmpty()) {
        for (int rawTid : bag.objectListOr(QStringLiteral("externalTubeMemberIds"))) {
            const int mappedTid = mapSymId(rawTid);
            if (mappedTid > 0) tubeHandlesForBoolean.append(QStringLiteral("T%1").arg(mappedTid));
        }
    }
    if (!tubeHandlesForBoolean.isEmpty()) {
        QStringList brepList;
        std::vector<int> tubeIds;
        for (const QString& th : tubeHandlesForBoolean) {
            TopoDS_Shape shp;
            int tid = -1;
            if (!resolveSolidOrTubeShape(th, topoReport, ws, shp, &tid, nullptr, errorOut)) return false;
            QString b64;
            if (!encodeShapeToInlineBrepZ(shp, b64)) {
                if (errorOut) *errorOut = QStringLiteral("Failed to encode external tool shape '%1'.").arg(th);
                return false;
            }
            brepList.append(b64);
            if (tid > 0) tubeIds.push_back(tid);
        }
        bag.setString(QStringLiteral("externalToolBrepsZ"), brepList.join(QLatin1Char(';')));
        bag.setObjectList(QStringLiteral("externalTubeMemberIds"), std::move(tubeIds));
        bag.setBool(QStringLiteral("hasExternalTools"), true);
    }

    // 4. Resolve Extrude UpToBody handle ("B2" or "T1" or symbolic upToBodyTubeId) -> upToBodyBrepZ (E3)
    if (bag.stringOr(QStringLiteral("upToBodyBrepZ")).isEmpty()) {
        QString h = bag.stringOr(QStringLiteral("upToBodyHandle")).trimmed();
        if (h.isEmpty() && bag.contains(QStringLiteral("upToBodyTubeId"))) {
            const int mappedTid = mapSymId(bag.objectRefOr(QStringLiteral("upToBodyTubeId"), bag.intOr(QStringLiteral("upToBodyTubeId"), -1)));
            if (mappedTid > 0) h = QStringLiteral("T%1").arg(mappedTid);
        }
        if (!h.isEmpty()) {
            TopoDS_Shape shp;
            if (!resolveSolidOrTubeShape(h, topoReport, ws, shp, nullptr, nullptr, errorOut)) return false;
            QString b64;
            if (!encodeShapeToInlineBrepZ(shp, b64)) {
                if (errorOut) *errorOut = QStringLiteral("Failed to encode upToBodyHandle '%1'.").arg(h);
                return false;
            }
            bag.setString(QStringLiteral("upToBodyBrepZ"), b64);
        }
    }

    // 5. Resolve Fillet faceLoopRefs (list of face handles -> deduplicated loop edgeRefs + inferred baseFeatureId)
    if (const auto* fl = bag.find(QStringLiteral("faceLoopRefs")); fl && !fl->stringList.isEmpty()) {
        std::vector<Model::TopoRef> loopEdges = bag.topoRefListOr(QStringLiteral("edgeRefs"));
        std::unordered_set<std::string> seenEdgeHandles;
        int inferredBase = bag.objectRefOr(QStringLiteral("baseFeatureId"), -1);
        for (const QString& fh : fl->stringList) {
            const BodyWingedGraph* body = nullptr;
            const BRepFaceNode* fn = findFaceNodeByHandle(topoReport, fh, &body);
            if (!fn || !body) {
                if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown FaceLoop handle '%1'.").arg(fh);
                return false;
            }
            if (inferredBase <= 0 && body->ownerFeatureId > 0) inferredBase = body->ownerFeatureId;
            for (const auto& en : body->edges) {
                bool onFace = false;
                for (const QString& af : en.adjacentFaceIds) {
                    if (af.compare(fn->id, Qt::CaseInsensitive) == 0) { onFace = true; break; }
                }
                if (onFace && en.topoRef.isValidRef() && seenEdgeHandles.insert(en.id.toStdString()).second) {
                    loopEdges.push_back(en.topoRef);
                }
            }
        }
        bag.setTopoRefList(QStringLiteral("edgeRefs"), std::move(loopEdges));
        if (inferredBase > 0) bag.setObjectRef(QStringLiteral("baseFeatureId"), inferredBase);
        bag.setTopoRefList(QStringLiteral("faceLoopRefs"), {});
    }

    // 6. Resolve Face Mate (fromFaceRef / toFaceRef -> planar fromPlane / toPlane) & Mirror / Circular Axis refs
    auto resolvePlanarFaceHandle = [&](const QString& key, Geometry::Plane& outPl, const char* errCode) -> bool {
        const auto* pv = bag.find(key);
        if (!pv || (pv->kind != Model::ParamKind::TopoRefSlot && pv->kind != Model::ParamKind::String) ||
            pv->stringVal.trimmed().isEmpty()) {
            return true;
        }
        const BRepFaceNode* fn = findFaceNodeByHandle(topoReport, pv->stringVal);
        if (!fn) {
            if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_TOPO_HANDLE: Unknown face handle '%1'.").arg(pv->stringVal);
            return false;
        }
        if (fn->surfType.compare(QLatin1String("Plane"), Qt::CaseInsensitive) != 0) {
            if (errorOut) *errorOut = QStringLiteral("%1: Face '%2' is '%3', not planar.").arg(QLatin1String(errCode), pv->stringVal, fn->surfType);
            return false;
        }
        outPl = makePlaneFromFaceNode(*fn);
        return true;
    };

    if (bag.contains(QStringLiteral("fromFaceRef")) && bag.contains(QStringLiteral("toFaceRef"))) {
        Geometry::Plane fp = Geometry::Plane::XY(), tp = Geometry::Plane::XY();
        if (!resolvePlanarFaceHandle(QStringLiteral("fromFaceRef"), fp, "ERR_FACE_MATE_REQUIRES_PLANAR_FACE")) return false;
        if (!resolvePlanarFaceHandle(QStringLiteral("toFaceRef"), tp, "ERR_FACE_MATE_REQUIRES_PLANAR_FACE")) return false;
        bag.setPlane(QStringLiteral("fromPlane"), fp);
        bag.setPlane(QStringLiteral("toPlane"), tp);
        bag.setBool(QStringLiteral("alignEnabled"), true);
    }
    if (const auto* mr = bag.find(QStringLiteral("mirrorFaceRef"));
        mr && (mr->kind == Model::ParamKind::TopoRefSlot || mr->kind == Model::ParamKind::String) &&
        !mr->stringVal.trimmed().isEmpty()) {
        Geometry::Plane mp = Geometry::Plane::YZ();
        if (!resolvePlanarFaceHandle(QStringLiteral("mirrorFaceRef"), mp, "ERR_MIRROR_REQUIRES_PLANAR_FACE")) return false;
        bag.setPlane(QStringLiteral("mirrorPlane"), mp);
    }
    if (const auto* ar = bag.find(QStringLiteral("axisTopoRef"));
        ar && (ar->kind == Model::ParamKind::TopoRefSlot || ar->kind == Model::ParamKind::String) &&
        !ar->stringVal.trimmed().isEmpty()) {
        if (const BRepFaceNode* fn = findFaceNodeByHandle(topoReport, ar->stringVal)) {
            bag.setVec3(QStringLiteral("axisOrigin"), fn->centroidMm);
            bag.setVec3(QStringLiteral("axisDirection"), fn->normalOrAxis.normalized());
        } else if (const BRepEdgeNode* en = findEdgeNodeByHandle(topoReport, ar->stringVal)) {
            bag.setVec3(QStringLiteral("axisOrigin"), en->centroidMm);
            bag.setVec3(QStringLiteral("axisDirection"), en->tangentOrAxis.normalized());
        }
    }

    return true;
}

bool resolveParamBagV2PostPass(Model::ParamBag& bag,
                               const BRepTopologyReport& topoReport,
                               const CadWorkspaceDocument& ws,
                               QString* /*errorOut*/)
{
    if (bag.contains(QStringLiteral("fullRoundFaceRefs")) && bag.objectRefOr(QStringLiteral("baseFeatureId"), -1) <= 0) {
        const auto refs = bag.topoRefListOr(QStringLiteral("fullRoundFaceRefs"));
        if (!refs.empty()) {
            const int fid = lookupOwnerFeatureIdForBodyId(topoReport, refs.front().bodyId);
            const int resolvedFid = (fid > 0) ? fid : refs.front().creatorFeatureId;
            if (resolvedFid > 0) bag.setObjectRef(QStringLiteral("baseFeatureId"), resolvedFid);
        }
    }
    if (bag.stringOr(QStringLiteral("scope")) == QLatin1String("Features") &&
        bag.objectRefOr(QStringLiteral("targetBodyId"), -1) <= 0) {
        const auto active = ws.partDocument().bodyRegistry().activeBodies();
        if (!active.empty() && active.back().lastFeatureId > 0) {
            bag.setObjectRef(QStringLiteral("targetBodyId"), active.back().lastFeatureId);
        }
    }
    return true;
}

} // namespace TubeCAD::Workspace::detail
