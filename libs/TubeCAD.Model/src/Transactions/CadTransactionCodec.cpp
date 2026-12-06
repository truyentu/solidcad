// libs/TubeCAD.Model/src/Transactions/CadTransactionCodec.cpp
// Layer 2 JSON codec, SketchStateSnapshot capture/restore & deterministic state hashing for CadTransaction.
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include "Persistence/ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>

namespace TubeCAD::Model {

QString cadActorKindToString(CadActorKind actor)
{
    switch (actor) {
        case CadActorKind::UserCard:          return QStringLiteral("UserCard");
        case CadActorKind::Instant3D:         return QStringLiteral("Instant3D");
        case CadActorKind::SketchInteractive: return QStringLiteral("SketchInteractive");
        case CadActorKind::AiCoPilot:         return QStringLiteral("AiCoPilot");
        case CadActorKind::MacroTubeScript:   return QStringLiteral("MacroTubeScript");
    }
    return QStringLiteral("UserCard");
}

CadActorKind cadActorKindFromString(const QString& s)
{
    if (s == QLatin1String("Instant3D"))         return CadActorKind::Instant3D;
    if (s == QLatin1String("SketchInteractive")) return CadActorKind::SketchInteractive;
    if (s == QLatin1String("AiCoPilot"))         return CadActorKind::AiCoPilot;
    if (s == QLatin1String("MacroTubeScript"))   return CadActorKind::MacroTubeScript;
    return CadActorKind::UserCard;
}

SketchStateSnapshot SketchStateSnapshot::capture(const Sketch& sketch)
{
    SketchStateSnapshot s;
    for (auto* pt : sketch.points()) {
        if (pt) s.points.push_back({pt->id(), pt->x(), pt->y(), pt->isConstruction()});
    }
    for (auto* ln : sketch.lines()) {
        if (ln && ln->startPoint() && ln->endPoint()) {
            s.lines.push_back({ln->id(), ln->startPoint()->id(), ln->endPoint()->id(), ln->isConstruction()});
        }
    }
    for (auto* cir : sketch.circles()) {
        if (cir && cir->center()) {
            s.circles.push_back({cir->id(), cir->center()->id(), cir->radius(), cir->isConstruction()});
        }
    }
    for (auto* arc : sketch.arcs()) {
        if (arc && arc->center() && arc->startPoint() && arc->endPoint()) {
            s.arcs.push_back({arc->id(), arc->center()->id(), arc->startPoint()->id(), arc->endPoint()->id(), arc->isConstruction()});
        }
    }
    s.constraints = sketch.constraints();
    s.dimensions = sketch.dimensions();
    s.nextEntityId = sketch.nextEntityId();
    s.nextConstraintId = sketch.nextConstraintId();
    s.nextDimensionId = sketch.nextDimensionId();
    return s;
}

void SketchStateSnapshot::restore(Sketch& sketch, const SketchStateSnapshot& snap, bool runSolve)
{
    // Clear all dimensions and constraints first while preserving surviving entity objects (pointer stability!)
    std::vector<int> existingDimIds;
    for (const auto& d : sketch.dimensions()) existingDimIds.push_back(d.id);
    for (int did : existingDimIds) sketch.removeDimension(did);

    std::vector<int> existingConIds;
    for (const auto& c : sketch.constraints()) existingConIds.push_back(c.id);
    for (int cid : existingConIds) sketch.removeConstraint(cid);

    auto hasPointInSnap = [&](int id) {
        return std::any_of(snap.points.begin(), snap.points.end(), [id](const PointRec& p) { return p.id == id; });
    };
    auto matchingLineInSnap = [&](int id, int sId, int eId) {
        return std::any_of(snap.lines.begin(), snap.lines.end(),
            [id, sId, eId](const LineRec& l) { return l.id == id && l.startId == sId && l.endId == eId; });
    };
    auto matchingCircleInSnap = [&](int id, int cId) {
        return std::any_of(snap.circles.begin(), snap.circles.end(),
            [id, cId](const CircleRec& c) { return c.id == id && c.centerId == cId; });
    };
    auto matchingArcInSnap = [&](int id, int cId, int sId, int eId) {
        return std::any_of(snap.arcs.begin(), snap.arcs.end(),
            [id, cId, sId, eId](const ArcRec& a) { return a.id == id && a.centerId == cId && a.startId == sId && a.endId == eId; });
    };

    // Remove stale curves before stale points
    std::vector<int> staleCurveIds;
    std::vector<int> stalePointIds;
    for (auto* ent : sketch.entities()) {
        if (!ent) continue;
        if (ent->type() == SketchEntityType::Line) {
            auto* ln = static_cast<SketchLine*>(ent);
            if (!ln->startPoint() || !ln->endPoint() ||
                !matchingLineInSnap(ln->id(), ln->startPoint()->id(), ln->endPoint()->id())) {
                staleCurveIds.push_back(ln->id());
            }
        } else if (ent->type() == SketchEntityType::Circle) {
            auto* cir = static_cast<SketchCircle*>(ent);
            if (!cir->center() || !matchingCircleInSnap(cir->id(), cir->center()->id())) {
                staleCurveIds.push_back(cir->id());
            }
        } else if (ent->type() == SketchEntityType::Arc) {
            auto* arc = static_cast<SketchArc*>(ent);
            if (!arc->center() || !arc->startPoint() || !arc->endPoint() ||
                !matchingArcInSnap(arc->id(), arc->center()->id(), arc->startPoint()->id(), arc->endPoint()->id())) {
                staleCurveIds.push_back(arc->id());
            }
        } else if (ent->type() == SketchEntityType::Point) {
            if (!hasPointInSnap(ent->id())) stalePointIds.push_back(ent->id());
        }
    }
    for (int id : staleCurveIds) sketch.removeEntity(id);
    for (int id : stalePointIds) sketch.removeEntity(id);

    for (const auto& p : snap.points) {
        if (auto* existing = dynamic_cast<SketchPoint*>(sketch.entity(p.id))) {
            sketch.setPointPosition(p.id, p.x, p.y);
            existing->setConstruction(p.construction);
        } else {
            sketch.addPointWithId(p.id, p.x, p.y, p.construction);
        }
    }
    for (const auto& l : snap.lines) {
        if (auto* existing = dynamic_cast<SketchLine*>(sketch.entity(l.id))) {
            existing->setConstruction(l.construction);
        } else {
            auto* sp = dynamic_cast<SketchPoint*>(sketch.entity(l.startId));
            auto* ep = dynamic_cast<SketchPoint*>(sketch.entity(l.endId));
            if (sp && ep) sketch.addLineWithId(l.id, sp, ep, l.construction);
        }
    }
    for (const auto& c : snap.circles) {
        if (auto* existing = dynamic_cast<SketchCircle*>(sketch.entity(c.id))) {
            sketch.setCircleRadius(c.id, c.radius);
            existing->setConstruction(c.construction);
        } else {
            auto* cp = dynamic_cast<SketchPoint*>(sketch.entity(c.centerId));
            if (cp) sketch.addCircleWithId(c.id, cp, c.radius, c.construction);
        }
    }
    for (const auto& a : snap.arcs) {
        if (auto* existing = dynamic_cast<SketchArc*>(sketch.entity(a.id))) {
            existing->setConstruction(a.construction);
        } else {
            auto* cp = dynamic_cast<SketchPoint*>(sketch.entity(a.centerId));
            auto* sp = dynamic_cast<SketchPoint*>(sketch.entity(a.startId));
            auto* ep = dynamic_cast<SketchPoint*>(sketch.entity(a.endId));
            if (cp && sp && ep) sketch.addArcWithId(a.id, cp, sp, ep, a.construction);
        }
    }
    for (const auto& cr : snap.constraints) {
        sketch.addConstraintRecord(cr);
    }
    for (const auto& dim : snap.dimensions) {
        sketch.addDimensionInfo(dim);
    }
    sketch.forceSetNextIds(snap.nextEntityId, snap.nextConstraintId, snap.nextDimensionId);
    if (runSolve) sketch.solve();
}

QJsonObject SketchStateSnapshot::toJson() const
{
    QJsonObject o;
    QJsonArray pts, lns, cirs, arcsArr, cons, dims;
    for (const auto& p : points) pts.append(QJsonObject{{QStringLiteral("id"), p.id}, {QStringLiteral("x"), p.x}, {QStringLiteral("y"), p.y}, {QStringLiteral("c"), p.construction}});
    for (const auto& l : lines)  lns.append(QJsonObject{{QStringLiteral("id"), l.id}, {QStringLiteral("s"), l.startId}, {QStringLiteral("e"), l.endId}, {QStringLiteral("c"), l.construction}});
    for (const auto& c : circles) cirs.append(QJsonObject{{QStringLiteral("id"), c.id}, {QStringLiteral("center"), c.centerId}, {QStringLiteral("r"), c.radius}, {QStringLiteral("c"), c.construction}});
    for (const auto& a : this->arcs) arcsArr.append(QJsonObject{{QStringLiteral("id"), a.id}, {QStringLiteral("center"), a.centerId}, {QStringLiteral("s"), a.startId}, {QStringLiteral("e"), a.endId}, {QStringLiteral("c"), a.construction}});
    for (const auto& cr : constraints) {
        QJsonObject co{
            {QStringLiteral("id"), cr.id},
            {QStringLiteral("type"), static_cast<int>(cr.type)},
            {QStringLiteral("e1"), cr.entity1Id},
            {QStringLiteral("e2"), cr.entity2Id},
            {QStringLiteral("val"), cr.value}
        };
        if (cr.entity3Id >= 0) co[QStringLiteral("e3")] = cr.entity3Id;
        if (cr.flags != 0) co[QStringLiteral("fl")] = cr.flags;
        cons.append(co);
    }
    for (const auto& d : dimensions) {
        QJsonObject dobj{
            {QStringLiteral("id"), d.id},
            {QStringLiteral("cid"), d.constraintId},
            {QStringLiteral("type"), static_cast<int>(d.type)},
            {QStringLiteral("e1"), d.entity1Id},
            {QStringLiteral("e2"), d.entity2Id},
            {QStringLiteral("val"), d.value},
            {QStringLiteral("dx"), d.displayX},
            {QStringLiteral("dy"), d.displayY},
            {QStringLiteral("off"), d.offsetDistance}
        };
        if (d.isDriven) dobj[QStringLiteral("drv")] = true;
        if (d.constraintSign != 1.0) dobj[QStringLiteral("sgn")] = d.constraintSign;
        if (d.angleSupplementary) dobj[QStringLiteral("sup")] = true;
        if (d.anchorMode1 != 0) dobj[QStringLiteral("a1")] = d.anchorMode1;
        if (d.anchorMode2 != 0) dobj[QStringLiteral("a2")] = d.anchorMode2;
        if (!d.expression.isEmpty()) dobj[QStringLiteral("expr")] = d.expression;
        dims.append(dobj);
    }
    o[QStringLiteral("points")] = pts;
    o[QStringLiteral("lines")] = lns;
    o[QStringLiteral("circles")] = cirs;
    o[QStringLiteral("arcs")] = arcsArr;
    o[QStringLiteral("constraints")] = cons;
    o[QStringLiteral("dimensions")] = dims;
    o[QStringLiteral("nextEntityId")] = nextEntityId;
    o[QStringLiteral("nextConstraintId")] = nextConstraintId;
    o[QStringLiteral("nextDimensionId")] = nextDimensionId;
    return o;
}

bool SketchStateSnapshot::fromJson(const QJsonObject& o, SketchStateSnapshot& out, QString*)
{
    out = SketchStateSnapshot{};
    for (const QJsonValue& v : o.value(QStringLiteral("points")).toArray()) {
        const auto jo = v.toObject();
        out.points.push_back({jo.value(QStringLiteral("id")).toInt(), jo.value(QStringLiteral("x")).toDouble(), jo.value(QStringLiteral("y")).toDouble(), jo.value(QStringLiteral("c")).toBool()});
    }
    for (const QJsonValue& v : o.value(QStringLiteral("lines")).toArray()) {
        const auto jo = v.toObject();
        out.lines.push_back({jo.value(QStringLiteral("id")).toInt(), jo.value(QStringLiteral("s")).toInt(), jo.value(QStringLiteral("e")).toInt(), jo.value(QStringLiteral("c")).toBool()});
    }
    for (const QJsonValue& v : o.value(QStringLiteral("circles")).toArray()) {
        const auto jo = v.toObject();
        out.circles.push_back({jo.value(QStringLiteral("id")).toInt(), jo.value(QStringLiteral("center")).toInt(), jo.value(QStringLiteral("r")).toDouble(), jo.value(QStringLiteral("c")).toBool()});
    }
    for (const QJsonValue& v : o.value(QStringLiteral("arcs")).toArray()) {
        const auto jo = v.toObject();
        out.arcs.push_back({jo.value(QStringLiteral("id")).toInt(), jo.value(QStringLiteral("center")).toInt(), jo.value(QStringLiteral("s")).toInt(), jo.value(QStringLiteral("e")).toInt(), jo.value(QStringLiteral("c")).toBool()});
    }
    for (const QJsonValue& v : o.value(QStringLiteral("constraints")).toArray()) {
        const auto jo = v.toObject();
        out.constraints.push_back({
            jo.value(QStringLiteral("id")).toInt(),
            static_cast<Solver::ConstraintType>(jo.value(QStringLiteral("type")).toInt()),
            jo.value(QStringLiteral("e1")).toInt(-1),
            jo.value(QStringLiteral("e2")).toInt(-1),
            jo.value(QStringLiteral("val")).toDouble(),
            jo.value(QStringLiteral("e3")).toInt(-1),
            jo.value(QStringLiteral("fl")).toInt(0)
        });
    }
    for (const QJsonValue& v : o.value(QStringLiteral("dimensions")).toArray()) {
        const auto jo = v.toObject();
        DimensionInfo d;
        d.id = jo.value(QStringLiteral("id")).toInt();
        d.constraintId = jo.value(QStringLiteral("cid")).toInt(-1);
        d.type = static_cast<DimensionType>(jo.value(QStringLiteral("type")).toInt());
        d.entity1Id = jo.value(QStringLiteral("e1")).toInt(-1);
        d.entity2Id = jo.value(QStringLiteral("e2")).toInt(-1);
        d.value = jo.value(QStringLiteral("val")).toDouble();
        d.displayX = jo.value(QStringLiteral("dx")).toDouble();
        d.displayY = jo.value(QStringLiteral("dy")).toDouble();
        if (jo.contains(QStringLiteral("off"))) d.offsetDistance = jo.value(QStringLiteral("off")).toDouble(d.offsetDistance);
        d.isDriven = jo.value(QStringLiteral("drv")).toBool(false);
        d.constraintSign = jo.value(QStringLiteral("sgn")).toDouble(1.0);
        d.angleSupplementary = jo.value(QStringLiteral("sup")).toBool(false);
        d.anchorMode1 = jo.value(QStringLiteral("a1")).toInt(0);
        d.anchorMode2 = jo.value(QStringLiteral("a2")).toInt(0);
        d.expression = jo.value(QStringLiteral("expr")).toString();
        out.dimensions.push_back(d);
    }
    out.nextEntityId = o.value(QStringLiteral("nextEntityId")).toInt(1);
    out.nextConstraintId = o.value(QStringLiteral("nextConstraintId")).toInt(1);
    out.nextDimensionId = o.value(QStringLiteral("nextDimensionId")).toInt(1);
    return true;
}

QJsonObject SketchSubOp::toJson() const
{
    return QJsonObject{
        {QStringLiteral("kind"), static_cast<int>(kind)},
        {QStringLiteral("constraintType"), static_cast<int>(constraintType)},
        {QStringLiteral("targetId"), targetId},
        {QStringLiteral("entity1Id"), entity1Id},
        {QStringLiteral("entity2Id"), entity2Id},
        {QStringLiteral("value"), value},
        {QStringLiteral("valueY"), valueY}
    };
}

bool SketchSubOp::fromJson(const QJsonObject& obj, SketchSubOp& out, QString*)
{
    out.kind = static_cast<SketchSubOpKind>(obj.value(QStringLiteral("kind")).toInt(0));
    out.constraintType = static_cast<Solver::ConstraintType>(obj.value(QStringLiteral("constraintType")).toInt(0));
    out.targetId = obj.value(QStringLiteral("targetId")).toInt(-1);
    out.entity1Id = obj.value(QStringLiteral("entity1Id")).toInt(-1);
    out.entity2Id = obj.value(QStringLiteral("entity2Id")).toInt(-1);
    out.value = obj.value(QStringLiteral("value")).toDouble(0.0);
    out.valueY = obj.value(QStringLiteral("valueY")).toDouble(0.0);
    return true;
}

QJsonObject CadTransaction::toJson() const
{
    QJsonObject root;
    root[QStringLiteral("txId")] = txId;
    root[QStringLiteral("schemaVersion")] = schemaVersion;
    root[QStringLiteral("actor")] = cadActorKindToString(actor);
    root[QStringLiteral("intentSummary")] = intentSummary;
    root[QStringLiteral("dragCoalesced")] = dragCoalesced;

    QJsonArray opsArr;
    for (const auto& op : ops) {
        std::visit([&](const auto& item) {
            using T = std::decay_t<decltype(item)>;
            QJsonObject jo;
            if constexpr (std::is_same_v<T, CreateFeatureOp>) {
                jo[QStringLiteral("op")] = QStringLiteral("CreateFeatureOp");
                jo[QStringLiteral("featureId")] = item.featureId;
                jo[QStringLiteral("typeId")] = item.typeId;
                jo[QStringLiteral("name")] = item.name;
                jo[QStringLiteral("params")] = item.params.toJson();
            } else if constexpr (std::is_same_v<T, UpdateFeatureParamsOp>) {
                jo[QStringLiteral("op")] = QStringLiteral("UpdateFeatureParamsOp");
                jo[QStringLiteral("featureId")] = item.featureId;
                jo[QStringLiteral("beforeParams")] = item.beforeParams.toJson();
                jo[QStringLiteral("afterParams")] = item.afterParams.toJson();
            } else if constexpr (std::is_same_v<T, DeleteFeatureOp>) {
                jo[QStringLiteral("op")] = QStringLiteral("DeleteFeatureOp");
                jo[QStringLiteral("featureIds")] = detail::intVectorToJson(item.featureIds);
            } else if constexpr (std::is_same_v<T, SetSuppressedOp>) {
                jo[QStringLiteral("op")] = QStringLiteral("SetSuppressedOp");
                jo[QStringLiteral("featureId")] = item.featureId;
                jo[QStringLiteral("beforeSuppressed")] = item.beforeSuppressed;
                jo[QStringLiteral("afterSuppressed")] = item.afterSuppressed;
            } else if constexpr (std::is_same_v<T, SetRollbackIndexOp>) {
                jo[QStringLiteral("op")] = QStringLiteral("SetRollbackIndexOp");
                jo[QStringLiteral("beforeRollbackIndex")] = item.beforeRollbackIndex;
                jo[QStringLiteral("afterRollbackIndex")] = item.afterRollbackIndex;
            } else if constexpr (std::is_same_v<T, PatchSketchOp>) {
                jo[QStringLiteral("op")] = QStringLiteral("PatchSketchOp");
                jo[QStringLiteral("sketchId")] = item.sketchId;
                jo[QStringLiteral("summary")] = item.summary;
                QJsonArray subs;
                for (const auto& s : item.subOps) subs.append(s.toJson());
                jo[QStringLiteral("subOps")] = subs;
                if (item.afterSnapshot.has_value()) jo[QStringLiteral("afterSnapshot")] = item.afterSnapshot->toJson();
            } else if constexpr (std::is_same_v<T, CreateDatumPlaneOp>) {
                jo[QStringLiteral("op")] = QStringLiteral("CreateDatumPlaneOp");
                jo[QStringLiteral("planeId")] = item.planeId;
                jo[QStringLiteral("name")] = item.name;
                jo[QStringLiteral("plane")] = ParamValue::fromPlane(item.plane).toJson();
            } else if constexpr (std::is_same_v<T, CreateSketchOp>) {
                jo[QStringLiteral("op")] = QStringLiteral("CreateSketchOp");
                jo[QStringLiteral("sketchId")] = item.sketchId;
                jo[QStringLiteral("name")] = item.name;
                jo[QStringLiteral("supportKind")] = item.supportKind;
                jo[QStringLiteral("plane")] = ParamValue::fromPlane(item.plane).toJson();
                jo[QStringLiteral("referencePlaneId")] = item.referencePlaneId;
                jo[QStringLiteral("referencePlaneName")] = item.referencePlaneName;
                jo[QStringLiteral("hostFeatureId")] = item.hostFeatureId;
                if (item.hostFaceRef.isValidRef()) {
                    jo[QStringLiteral("hostFaceRef")] = ParamValue::fromTopoRef(item.hostFaceRef).toJson();
                }
                if (!item.hostFaceHandle.isEmpty()) {
                    jo[QStringLiteral("hostFaceHandle")] = item.hostFaceHandle;
                }
                jo[QStringLiteral("flipNormal")] = item.flipNormal;
                jo[QStringLiteral("initialSnapshot")] = item.initialSnapshot.toJson();
            } else if constexpr (std::is_same_v<T, WorkspaceDomainOp>) {
                jo[QStringLiteral("op")] = QStringLiteral("WorkspaceDomainOp");
                jo[QStringLiteral("domainTypeId")] = item.domainTypeId;
                jo[QStringLiteral("name")] = item.name;
                jo[QStringLiteral("params")] = item.params.toJson();
            }
            opsArr.append(jo);
        }, op);
    }
    root[QStringLiteral("ops")] = opsArr;
    return root;
}

bool CadTransaction::fromJson(const QJsonObject& obj, CadTransaction& out, QString* errorOut)
{
    out = CadTransaction{};
    out.txId = obj.value(QStringLiteral("txId")).toString();
    out.schemaVersion = obj.value(QStringLiteral("schemaVersion")).toInt(1);
    out.actor = cadActorKindFromString(obj.value(QStringLiteral("actor")).toString());
    out.intentSummary = obj.value(QStringLiteral("intentSummary")).toString();
    out.dragCoalesced = obj.value(QStringLiteral("dragCoalesced")).toBool(false);

    for (const QJsonValue& v : obj.value(QStringLiteral("ops")).toArray()) {
        if (!v.isObject()) return false;
        const QJsonObject jo = v.toObject();
        const QString opType = jo.value(QStringLiteral("op")).toString();
        if (opType == QLatin1String("CreateFeatureOp")) {
            CreateFeatureOp c;
            c.featureId = jo.value(QStringLiteral("featureId")).toInt(-1);
            c.typeId = jo.value(QStringLiteral("typeId")).toString();
            c.name = jo.value(QStringLiteral("name")).toString();
            if (!ParamBag::fromJson(jo.value(QStringLiteral("params")).toObject(), c.params, errorOut)) return false;
            out.ops.push_back(std::move(c));
        } else if (opType == QLatin1String("UpdateFeatureParamsOp")) {
            UpdateFeatureParamsOp u;
            u.featureId = jo.value(QStringLiteral("featureId")).toInt(-1);
            if (!ParamBag::fromJson(jo.value(QStringLiteral("beforeParams")).toObject(), u.beforeParams, errorOut)) return false;
            if (!ParamBag::fromJson(jo.value(QStringLiteral("afterParams")).toObject(), u.afterParams, errorOut)) return false;
            out.ops.push_back(std::move(u));
        } else if (opType == QLatin1String("DeleteFeatureOp")) {
            DeleteFeatureOp d;
            for (const QJsonValue& iv : jo.value(QStringLiteral("featureIds")).toArray()) d.featureIds.push_back(iv.toInt());
            out.ops.push_back(std::move(d));
        } else if (opType == QLatin1String("SetSuppressedOp")) {
            out.ops.push_back(SetSuppressedOp{
                jo.value(QStringLiteral("featureId")).toInt(-1),
                jo.value(QStringLiteral("beforeSuppressed")).toBool(false),
                jo.value(QStringLiteral("afterSuppressed")).toBool(true)
            });
        } else if (opType == QLatin1String("SetRollbackIndexOp")) {
            out.ops.push_back(SetRollbackIndexOp{
                jo.value(QStringLiteral("beforeRollbackIndex")).toInt(-1),
                jo.value(QStringLiteral("afterRollbackIndex")).toInt(-1)
            });
        } else if (opType == QLatin1String("PatchSketchOp")) {
            PatchSketchOp p;
            p.sketchId = jo.value(QStringLiteral("sketchId")).toInt(-1);
            p.summary = jo.value(QStringLiteral("summary")).toString();
            for (const QJsonValue& sv : jo.value(QStringLiteral("subOps")).toArray()) {
                SketchSubOp s;
                SketchSubOp::fromJson(sv.toObject(), s, errorOut);
                p.subOps.push_back(s);
            }
            if (jo.contains(QStringLiteral("afterSnapshot"))) {
                SketchStateSnapshot snap;
                SketchStateSnapshot::fromJson(jo.value(QStringLiteral("afterSnapshot")).toObject(), snap, errorOut);
                p.afterSnapshot = std::move(snap);
            }
            out.ops.push_back(std::move(p));
        } else if (opType == QLatin1String("CreateDatumPlaneOp")) {
            CreateDatumPlaneOp dp;
            dp.planeId = jo.value(QStringLiteral("planeId")).toInt(-1);
            dp.name = jo.value(QStringLiteral("name")).toString();
            ParamValue pv;
            if (jo.contains(QStringLiteral("plane")) && ParamValue::fromJson(jo.value(QStringLiteral("plane")).toObject(), pv, errorOut)) {
                dp.plane = pv.planeVal;
            }
            out.ops.push_back(std::move(dp));
        } else if (opType == QLatin1String("CreateSketchOp")) {
            CreateSketchOp cs;
            cs.sketchId = jo.value(QStringLiteral("sketchId")).toInt(-1);
            cs.name = jo.value(QStringLiteral("name")).toString();
            cs.supportKind = jo.value(QStringLiteral("supportKind")).toString(QStringLiteral("Plane"));
            ParamValue plPv;
            if (jo.contains(QStringLiteral("plane")) && ParamValue::fromJson(jo.value(QStringLiteral("plane")).toObject(), plPv, errorOut)) {
                cs.plane = plPv.planeVal;
            }
            cs.referencePlaneId = jo.value(QStringLiteral("referencePlaneId")).toInt(0);
            cs.referencePlaneName = jo.value(QStringLiteral("referencePlaneName")).toString();
            cs.hostFeatureId = jo.value(QStringLiteral("hostFeatureId")).toInt(-1);
            ParamValue refPv;
            if (jo.contains(QStringLiteral("hostFaceRef")) && ParamValue::fromJson(jo.value(QStringLiteral("hostFaceRef")).toObject(), refPv, errorOut)) {
                cs.hostFaceRef = refPv.topoRef;
            }
            cs.hostFaceHandle = jo.value(QStringLiteral("hostFaceHandle")).toString();
            cs.flipNormal = jo.value(QStringLiteral("flipNormal")).toBool(false);
            if (jo.contains(QStringLiteral("initialSnapshot"))) {
                SketchStateSnapshot::fromJson(jo.value(QStringLiteral("initialSnapshot")).toObject(), cs.initialSnapshot, errorOut);
            }
            out.ops.push_back(std::move(cs));
        } else if (opType == QLatin1String("WorkspaceDomainOp")) {
            WorkspaceDomainOp wd;
            wd.domainTypeId = jo.value(QStringLiteral("domainTypeId")).toString();
            wd.name = jo.value(QStringLiteral("name")).toString();
            if (!ParamBag::fromJson(jo.value(QStringLiteral("params")).toObject(), wd.params, errorOut)) return false;
            out.ops.push_back(std::move(wd));
        } else {
            if (errorOut) *errorOut = QStringLiteral("Unknown CadOp '%1'").arg(opType);
            return false;
        }
    }
    return true;
}

QString CadTransactionExecutor::computeDocumentStateHash(const PartDocument& doc)
{
    QCryptographicHash sha(QCryptographicHash::Sha256);
    sha.addData(QByteArray::number(doc.rollbackIndex()));
    sha.addData("|sk:");
    for (const Sketch* sk : doc.sketches()) {
        if (!sk) continue;
        sha.addData(QJsonDocument(SketchStateSnapshot::capture(*sk).toJson()).toJson(QJsonDocument::Compact));
    }
    sha.addData("|ft:");
    for (const IFeature* f : doc.features()) {
        if (!f) continue;
        sha.addData(QByteArray::number(f->id()));
        sha.addData(f->isSuppressed() ? ":1:" : ":0:");
        if (const auto* def = FeatureRegistry::instance().findByFeature(*f)) {
            sha.addData(QJsonDocument(def->extractParams(*f).toJson()).toJson(QJsonDocument::Compact));
        } else {
            sha.addData(f->typeName().toUtf8());
        }
    }
    return QString::fromLatin1(sha.result().toHex().left(24));
}

} // namespace TubeCAD::Model
