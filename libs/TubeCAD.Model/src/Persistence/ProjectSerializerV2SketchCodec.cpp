// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SketchCodec.cpp
// Sketch JSON serialization/deserialization extracted from ProjectSerializerV2Codec.cpp (backward-compatible v2).
#include "ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace TubeCAD::Model::detail {

namespace {

void setErr(QString* out, const QString& msg) { if (out) *out = msg; }

template <typename Enum, size_t N>
QString lookupEnumName(Enum value, const std::pair<Enum, const char*> (&table)[N], const char* fallback)
{
    for (const auto& entry : table) {
        if (entry.first == value) return QString::fromLatin1(entry.second);
    }
    return QString::fromLatin1(fallback);
}

template <typename Enum, size_t N>
bool parseEnumName(const QString& text, const std::pair<Enum, const char*> (&table)[N], Enum& out)
{
    for (const auto& entry : table) {
        if (text == QLatin1String(entry.second)) {
            out = entry.first;
            return true;
        }
    }
    return false;
}

using CT = Solver::ConstraintType;
constexpr std::pair<CT, const char*> kConstraintNames[] = {
    {CT::Coincident, "Coincident"},             {CT::Fixed, "Fixed"},
    {CT::Horizontal, "Horizontal"},             {CT::Vertical, "Vertical"},
    {CT::Parallel, "Parallel"},                 {CT::Perpendicular, "Perpendicular"},
    {CT::Equal, "Equal"},                       {CT::PointOnLine, "PointOnLine"},
    {CT::PointOnCircle, "PointOnCircle"},       {CT::Tangent, "Tangent"},
    {CT::Distance, "Distance"},                 {CT::Angle, "Angle"},
    {CT::Radius, "Radius"},                     {CT::Diameter, "Diameter"},
    {CT::HorizontalDistance, "HorizontalDistance"},
    {CT::VerticalDistance, "VerticalDistance"},
    {CT::Symmetric, "Symmetric"},               {CT::Collinear, "Collinear"},
    {CT::Concentric, "Concentric"},
};

constexpr std::pair<DimensionType, const char*> kDimensionNames[] = {
    {DimensionType::Length, "Length"},
    {DimensionType::Distance, "Distance"},
    {DimensionType::Radius, "Radius"},
    {DimensionType::Diameter, "Diameter"},
    {DimensionType::Angle, "Angle"},
    {DimensionType::HorizontalDistance, "HorizontalDistance"},
    {DimensionType::VerticalDistance, "VerticalDistance"},
    {DimensionType::Diametral, "Diametral"},
};

} // namespace

QJsonObject serializeSketch(const Sketch& sk)
{
    QJsonArray ents;
    for (const auto* p : sk.points()) {
        ents.append(QJsonObject{
            {QStringLiteral("id"), p->id()}, {QStringLiteral("type"), QStringLiteral("Point")},
            {QStringLiteral("x"), p->x()}, {QStringLiteral("y"), p->y()},
            {QStringLiteral("construction"), p->isConstruction()}
        });
    }
    for (const auto* l : sk.lines()) {
        ents.append(QJsonObject{
            {QStringLiteral("id"), l->id()}, {QStringLiteral("type"), QStringLiteral("Line")},
            {QStringLiteral("startPointId"), l->startPoint() ? l->startPoint()->id() : -1},
            {QStringLiteral("endPointId"), l->endPoint() ? l->endPoint()->id() : -1},
            {QStringLiteral("construction"), l->isConstruction()}
        });
    }
    for (const auto* c : sk.circles()) {
        ents.append(QJsonObject{
            {QStringLiteral("id"), c->id()}, {QStringLiteral("type"), QStringLiteral("Circle")},
            {QStringLiteral("centerPointId"), c->center() ? c->center()->id() : -1},
            {QStringLiteral("radius"), c->radius()},
            {QStringLiteral("construction"), c->isConstruction()}
        });
    }
    for (const auto* a : sk.arcs()) {
        ents.append(QJsonObject{
            {QStringLiteral("id"), a->id()}, {QStringLiteral("type"), QStringLiteral("Arc")},
            {QStringLiteral("centerPointId"), a->center() ? a->center()->id() : -1},
            {QStringLiteral("startPointId"), a->startPoint() ? a->startPoint()->id() : -1},
            {QStringLiteral("endPointId"), a->endPoint() ? a->endPoint()->id() : -1},
            {QStringLiteral("construction"), a->isConstruction()}
        });
    }

    QJsonArray cons;
    for (const auto& c : sk.constraints()) {
        QJsonObject co{
            {QStringLiteral("id"), c.id},
            {QStringLiteral("type"), lookupEnumName(c.type, kConstraintNames, "Coincident")},
            {QStringLiteral("entity1Id"), c.entity1Id},
            {QStringLiteral("entity2Id"), c.entity2Id},
            {QStringLiteral("value"), c.value}
        };
        if (c.entity3Id >= 0) co[QStringLiteral("entity3Id")] = c.entity3Id;
        if (c.flags != 0) co[QStringLiteral("flags")] = c.flags;
        cons.append(co);
    }

    QJsonArray dims;
    for (const auto& d : sk.dimensions()) {
        QJsonObject dobj{
            {QStringLiteral("id"), d.id}, {QStringLiteral("constraintId"), d.constraintId},
            {QStringLiteral("type"), lookupEnumName(d.type, kDimensionNames, "Distance")},
            {QStringLiteral("entity1Id"), d.entity1Id}, {QStringLiteral("entity2Id"), d.entity2Id},
            {QStringLiteral("value"), d.value},
            {QStringLiteral("displayX"), d.displayX}, {QStringLiteral("displayY"), d.displayY},
            {QStringLiteral("offsetDistance"), d.offsetDistance}, {QStringLiteral("isDriven"), d.isDriven}
        };
        if (d.constraintSign != 1.0) dobj[QStringLiteral("constraintSign")] = d.constraintSign;
        if (d.angleSupplementary) dobj[QStringLiteral("angleSupplementary")] = true;
        if (d.anchorMode1 != 0) dobj[QStringLiteral("anchorMode1")] = d.anchorMode1;
        if (d.anchorMode2 != 0) dobj[QStringLiteral("anchorMode2")] = d.anchorMode2;
        if (!d.expression.isEmpty()) dobj[QStringLiteral("expression")] = d.expression;
        dims.append(dobj);
    }

    QJsonObject out{
        {QStringLiteral("id"), sk.id()},
        {QStringLiteral("name"), sk.name()},
        {QStringLiteral("plane"), planeToJson(sk.plane())},
        {QStringLiteral("nextEntityId"), sk.nextEntityId()},
        {QStringLiteral("nextConstraintId"), sk.nextConstraintId()},
        {QStringLiteral("nextDimensionId"), sk.nextDimensionId()},
        {QStringLiteral("entities"), ents},
        {QStringLiteral("constraints"), cons},
        {QStringLiteral("dimensions"), dims}
    };
    const SketchHostSupport& sup = sk.hostSupport();
    if (sup.isParametric()) {
        QJsonObject hsObj{
            {QStringLiteral("kind"), sup.kind == SketchHostKind::ReferencePlane
                ? QStringLiteral("ReferencePlane") : QStringLiteral("SolidFace")},
            {QStringLiteral("referencePlaneId"), sup.referencePlaneId},
            {QStringLiteral("hostFeatureId"), sup.hostFeatureId},
            {QStringLiteral("flipNormal"), sup.flipNormal},
            {QStringLiteral("refNormalWorld"), vec3ToJson(sup.refNormalWorld[0], sup.refNormalWorld[1], sup.refNormalWorld[2])},
            {QStringLiteral("refUAxisWorld"), vec3ToJson(sup.refUAxisWorld[0], sup.refUAxisWorld[1], sup.refUAxisWorld[2])},
            {QStringLiteral("originOffsetLocal2D"), QJsonArray{sup.originOffsetLocal2D[0], sup.originOffsetLocal2D[1]}}
        };
        if (sup.kind == SketchHostKind::SolidFace && sup.faceRef.isValidRef()) {
            hsObj[QStringLiteral("faceRef")] = topoRefToJson(sup.faceRef);
        }
        out[QStringLiteral("hostSupport")] = hsObj;
    }
    return out;
}

bool deserializeSketch(const QJsonObject& so, PartDocument& doc, QString* errorOut)
{
    int sketchId = -1;
    if (!readStrictInt(so, QStringLiteral("id"), sketchId, true, -1, errorOut) || !isValidPositiveId(sketchId)) {
        setErr(errorOut, QStringLiteral("Invalid sketch ID in project JSON."));
        return false;
    }
    Geometry::Plane pl;
    if (!so.value(QStringLiteral("plane")).isObject() ||
        !jsonToPlane(so.value(QStringLiteral("plane")).toObject(), pl)) {
        setErr(errorOut, QStringLiteral("Invalid sketch plane for sketch %1.").arg(sketchId));
        return false;
    }
    for (const char* arrKey : {"entities", "constraints", "dimensions"}) {
        const QString k = QString::fromLatin1(arrKey);
        if (so.contains(k) && !so.value(k).isArray()) {
            setErr(errorOut, QStringLiteral("Sketch %1 field '%2' must be a JSON array.").arg(sketchId).arg(k));
            return false;
        }
    }
    int nextEnt = 1, nextCon = 1, nextDim = 1;
    if (!readStrictInt(so, QStringLiteral("nextEntityId"), nextEnt, false, 1, errorOut) ||
        !readStrictInt(so, QStringLiteral("nextConstraintId"), nextCon, false, 1, errorOut) ||
        !readStrictInt(so, QStringLiteral("nextDimensionId"), nextDim, false, 1, errorOut) ||
        !isValidPositiveId(nextEnt) || !isValidPositiveId(nextCon) || !isValidPositiveId(nextDim)) {
        setErr(errorOut, QStringLiteral("Invalid next-ID counters for sketch %1.").arg(sketchId));
        return false;
    }

    Sketch* sk = doc.addSketchWithId(sketchId, pl);
    if (!sk) {
        setErr(errorOut, QStringLiteral("Failed to create sketch %1.").arg(sketchId));
        return false;
    }
    sk->setName(so.value(QStringLiteral("name")).toString(sk->name()));

    std::unordered_set<int> entityIds;
    std::unordered_map<int, SketchPoint*> ptMap;
    const QJsonArray ents = so.value(QStringLiteral("entities")).toArray();

    for (const QJsonValue& ev : ents) {
        if (!ev.isObject()) {
            setErr(errorOut, QStringLiteral("Non-object entity in sketch %1.").arg(sketchId));
            return false;
        }
        const QJsonObject eo = ev.toObject();
        int eid = -1;
        if (!readStrictInt(eo, QStringLiteral("id"), eid, true, -1, errorOut) || !isValidPositiveId(eid)) {
            setErr(errorOut, QStringLiteral("Invalid entity ID in sketch %1.").arg(sketchId));
            return false;
        }
        if (!entityIds.insert(eid).second) {
            setErr(errorOut, QStringLiteral("Duplicate entity ID %1 in sketch %2.").arg(eid).arg(sketchId));
            return false;
        }
        const QString etype = eo.value(QStringLiteral("type")).toString();
        if (etype == QLatin1String("Point")) {
            double x = 0.0, y = 0.0;
            if (!readFiniteDouble(eo, QStringLiteral("x"), x, true, 0.0, errorOut) ||
                !readFiniteDouble(eo, QStringLiteral("y"), y, true, 0.0, errorOut)) {
                return false;
            }
            auto* pt = sk->addPointWithId(eid, x, y, eo.value(QStringLiteral("construction")).toBool(false));
            if (!pt) {
                setErr(errorOut, QStringLiteral("Failed to restore point %1 in sketch %2.").arg(eid).arg(sketchId));
                return false;
            }
            ptMap[eid] = pt;
        } else if (etype != QLatin1String("Line") && etype != QLatin1String("Circle") &&
                   etype != QLatin1String("Arc")) {
            setErr(errorOut, QStringLiteral("Unknown entity type '%1' in sketch %2.").arg(etype).arg(sketchId));
            return false;
        }
    }

    auto findPt = [&](int pid) -> SketchPoint* {
        const auto it = ptMap.find(pid);
        return (it != ptMap.end()) ? it->second : nullptr;
    };
    for (const QJsonValue& ev : ents) {
        const QJsonObject eo = ev.toObject();
        const QString etype = eo.value(QStringLiteral("type")).toString();
        const int eid = eo.value(QStringLiteral("id")).toInt();
        const bool cons = eo.value(QStringLiteral("construction")).toBool(false);
        if (etype == QLatin1String("Line")) {
            int p1Id = -1, p2Id = -1;
            if (!readStrictInt(eo, QStringLiteral("startPointId"), p1Id, true, -1, errorOut) ||
                !readStrictInt(eo, QStringLiteral("endPointId"), p2Id, true, -1, errorOut)) return false;
            SketchPoint* p1 = findPt(p1Id);
            SketchPoint* p2 = findPt(p2Id);
            if (!p1 || !p2 || !sk->addLineWithId(eid, p1, p2, cons)) {
                setErr(errorOut, QStringLiteral("Line %1 in sketch %2 references missing point.").arg(eid).arg(sketchId));
                return false;
            }
        } else if (etype == QLatin1String("Circle")) {
            int cId = -1;
            double radius = 0.0;
            if (!readStrictInt(eo, QStringLiteral("centerPointId"), cId, true, -1, errorOut) ||
                !readFiniteDouble(eo, QStringLiteral("radius"), radius, true, 0.0, errorOut)) return false;
            SketchPoint* c = findPt(cId);
            if (!c || radius <= 0.0 || !sk->addCircleWithId(eid, c, radius, cons)) {
                setErr(errorOut, QStringLiteral("Circle %1 in sketch %2 has missing center or invalid radius.").arg(eid).arg(sketchId));
                return false;
            }
        } else if (etype == QLatin1String("Arc")) {
            int cId = -1, sId = -1, eId = -1;
            if (!readStrictInt(eo, QStringLiteral("centerPointId"), cId, true, -1, errorOut) ||
                !readStrictInt(eo, QStringLiteral("startPointId"), sId, true, -1, errorOut) ||
                !readStrictInt(eo, QStringLiteral("endPointId"), eId, true, -1, errorOut)) return false;
            SketchPoint* c = findPt(cId);
            SketchPoint* s = findPt(sId);
            SketchPoint* e = findPt(eId);
            if (!c || !s || !e || !sk->addArcWithId(eid, c, s, e, cons)) {
                setErr(errorOut, QStringLiteral("Arc %1 in sketch %2 references missing point.").arg(eid).arg(sketchId));
                return false;
            }
        }
    }

    std::unordered_set<int> constraintIds;
    for (const QJsonValue& cv : so.value(QStringLiteral("constraints")).toArray()) {
        if (!cv.isObject()) {
            setErr(errorOut, QStringLiteral("Non-object constraint in sketch %1.").arg(sketchId));
            return false;
        }
        const QJsonObject co = cv.toObject();
        int cid = -1, e1 = -1, e2 = -1, e3 = -1, flags = 0;
        double cval = 0.0;
        if (!readStrictInt(co, QStringLiteral("id"), cid, true, -1, errorOut) || !isValidPositiveId(cid) ||
            !constraintIds.insert(cid).second) {
            setErr(errorOut, QStringLiteral("Invalid or duplicate constraint ID in sketch %1.").arg(sketchId));
            return false;
        }
        CT ct = CT::Coincident;
        if (!parseEnumName(co.value(QStringLiteral("type")).toString(), kConstraintNames, ct)) {
            setErr(errorOut, QStringLiteral("Unknown constraint type '%1' in sketch %2.")
                .arg(co.value(QStringLiteral("type")).toString()).arg(sketchId));
            return false;
        }
        if (!readStrictInt(co, QStringLiteral("entity1Id"), e1, true, -1, errorOut) ||
            !readStrictInt(co, QStringLiteral("entity2Id"), e2, false, -1, errorOut) ||
            !readStrictInt(co, QStringLiteral("entity3Id"), e3, false, -1, errorOut) ||
            !readStrictInt(co, QStringLiteral("flags"), flags, false, 0, errorOut) ||
            !readFiniteDouble(co, QStringLiteral("value"), cval, false, 0.0, errorOut)) {
            return false;
        }
        if (entityIds.count(e1) == 0 || (e2 >= 0 && entityIds.count(e2) == 0) || e2 < -1 ||
            (e3 >= 0 && entityIds.count(e3) == 0) || e3 < -1) {
            setErr(errorOut, QStringLiteral("Constraint %1 in sketch %2 references missing entity.").arg(cid).arg(sketchId));
            return false;
        }
        if (sk->addConstraintRecord({cid, ct, e1, e2, cval, e3, flags}) < 0) {
            setErr(errorOut, QStringLiteral("Failed to restore constraint %1 in sketch %2.").arg(cid).arg(sketchId));
            return false;
        }
    }

    std::unordered_set<int> dimIds;
    for (const QJsonValue& dv : so.value(QStringLiteral("dimensions")).toArray()) {
        if (!dv.isObject()) {
            setErr(errorOut, QStringLiteral("Non-object dimension in sketch %1.").arg(sketchId));
            return false;
        }
        const QJsonObject dObj = dv.toObject();
        DimensionInfo d;
        if (!readStrictInt(dObj, QStringLiteral("id"), d.id, true, -1, errorOut) || !isValidPositiveId(d.id) ||
            !dimIds.insert(d.id).second) {
            setErr(errorOut, QStringLiteral("Invalid or duplicate dimension ID in sketch %1.").arg(sketchId));
            return false;
        }
        if (!parseEnumName(dObj.value(QStringLiteral("type")).toString(), kDimensionNames, d.type)) {
            setErr(errorOut, QStringLiteral("Unknown dimension type '%1' in sketch %2.")
                .arg(dObj.value(QStringLiteral("type")).toString()).arg(sketchId));
            return false;
        }
        if (!readStrictInt(dObj, QStringLiteral("constraintId"), d.constraintId, false, -1, errorOut) ||
            !readStrictInt(dObj, QStringLiteral("entity1Id"), d.entity1Id, false, -1, errorOut) ||
            !readStrictInt(dObj, QStringLiteral("entity2Id"), d.entity2Id, false, -1, errorOut) ||
            !readFiniteDouble(dObj, QStringLiteral("value"), d.value, false, 0.0, errorOut) ||
            !readFiniteDouble(dObj, QStringLiteral("displayX"), d.displayX, false, 0.0, errorOut) ||
            !readFiniteDouble(dObj, QStringLiteral("displayY"), d.displayY, false, 0.0, errorOut) ||
            !readFiniteDouble(dObj, QStringLiteral("offsetDistance"), d.offsetDistance, false, 20.0, errorOut) ||
            !readFiniteDouble(dObj, QStringLiteral("constraintSign"), d.constraintSign, false, 1.0, errorOut) ||
            !readStrictInt(dObj, QStringLiteral("anchorMode1"), d.anchorMode1, false, 0, errorOut) ||
            !readStrictInt(dObj, QStringLiteral("anchorMode2"), d.anchorMode2, false, 0, errorOut)) {
            return false;
        }
        if ((d.constraintId >= 0 && constraintIds.count(d.constraintId) == 0) || d.constraintId < -1 ||
            (d.entity1Id >= 0 && entityIds.count(d.entity1Id) == 0) || d.entity1Id < -1 ||
            (d.entity2Id >= 0 && entityIds.count(d.entity2Id) == 0) || d.entity2Id < -1) {
            setErr(errorOut, QStringLiteral("Dimension %1 in sketch %2 references missing constraint/entity.")
                .arg(d.id).arg(sketchId));
            return false;
        }
        d.isDriven = dObj.value(QStringLiteral("isDriven")).toBool(false);
        d.angleSupplementary = dObj.value(QStringLiteral("angleSupplementary")).toBool(false);
        d.expression = dObj.value(QStringLiteral("expression")).toString();
        sk->addDimensionInfo(d);
    }

    sk->setNextIds(nextEnt, nextCon, nextDim);

    if (so.contains(QStringLiteral("hostSupport"))) {
        if (!so.value(QStringLiteral("hostSupport")).isObject()) {
            setErr(errorOut, QStringLiteral("hostSupport must be an object in sketch %1.").arg(sketchId));
            return false;
        }
        const QJsonObject ho = so.value(QStringLiteral("hostSupport")).toObject();
        const QString kindStr = ho.value(QStringLiteral("kind")).toString();
        SketchHostSupport sup;
        sup.flipNormal = ho.value(QStringLiteral("flipNormal")).toBool(false);
        if ((ho.contains(QStringLiteral("refNormalWorld")) &&
             !jsonToVec3(ho.value(QStringLiteral("refNormalWorld")), sup.refNormalWorld[0], sup.refNormalWorld[1], sup.refNormalWorld[2])) ||
            (ho.contains(QStringLiteral("refUAxisWorld")) &&
             !jsonToVec3(ho.value(QStringLiteral("refUAxisWorld")), sup.refUAxisWorld[0], sup.refUAxisWorld[1], sup.refUAxisWorld[2]))) {
            setErr(errorOut, QStringLiteral("Invalid hostSupport frame vectors in sketch %1.").arg(sketchId));
            return false;
        }
        if (ho.contains(QStringLiteral("originOffsetLocal2D"))) {
            const QJsonArray offArr = ho.value(QStringLiteral("originOffsetLocal2D")).toArray();
            if (offArr.size() != 2 || !offArr[0].isDouble() || !offArr[1].isDouble() ||
                !std::isfinite(offArr[0].toDouble()) || !std::isfinite(offArr[1].toDouble())) {
                setErr(errorOut, QStringLiteral("Invalid originOffsetLocal2D in sketch %1.").arg(sketchId));
                return false;
            }
            sup.originOffsetLocal2D = {offArr[0].toDouble(), offArr[1].toDouble()};
        }
        if (kindStr == QLatin1String("ReferencePlane")) {
            sup.kind = SketchHostKind::ReferencePlane;
            if (!readStrictInt(ho, QStringLiteral("referencePlaneId"), sup.referencePlaneId, true, 0, errorOut) ||
                !((sup.referencePlaneId >= -3 && sup.referencePlaneId <= -1) || isValidPositiveId(sup.referencePlaneId))) {
                setErr(errorOut, QStringLiteral("Invalid referencePlaneId in sketch %1.").arg(sketchId));
                return false;
            }
            sk->setHostSupport(sup);
        } else if (kindStr == QLatin1String("SolidFace")) {
            sup.kind = SketchHostKind::SolidFace;
            if (!readStrictInt(ho, QStringLiteral("hostFeatureId"), sup.hostFeatureId, true, -1, errorOut) ||
                !isValidPositiveId(sup.hostFeatureId) || !ho.value(QStringLiteral("faceRef")).isObject() ||
                !jsonToTopoRef(ho.value(QStringLiteral("faceRef")).toObject(), sup.faceRef, errorOut)) {
                setErr(errorOut, QStringLiteral("Invalid SolidFace hostSupport in sketch %1.").arg(sketchId));
                return false;
            }
            sk->setHostSupport(sup);
        } else if (kindStr != QLatin1String("FreePlane") && !kindStr.isEmpty()) {
            setErr(errorOut, QStringLiteral("Unknown SketchHostKind '%1' in sketch %2.").arg(kindStr).arg(sketchId));
            return false;
        }
    }
    return true;
}

} // namespace TubeCAD::Model::detail
