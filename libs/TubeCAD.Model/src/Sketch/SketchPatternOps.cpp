// libs/TubeCAD.Model/src/Sketch/SketchPatternOps.cpp
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include "ClosedProfileMath.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <cmath>
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace TubeCAD::Model {

namespace Detail {
void pruneOrphanSketchPoint(Sketch& sketch, SketchPoint* pt);
} // namespace Detail

namespace {

using Detail::kPi;
using Detail::pruneOrphanSketchPoint;

bool finiteVec2(const Eigen::Vector2d& v) { return std::isfinite(v.x()) && std::isfinite(v.y()); }

struct EntitySelection {
    std::vector<ISketchEntity*> targets;
    std::unordered_set<SketchPoint*> curvePointSet;
};

EntitySelection collectUniqueEntities(const Sketch& sketch, const std::vector<int>& entityIds)
{
    EntitySelection sel;
    std::unordered_set<int> seen;
    for (int id : entityIds) {
        if (!seen.insert(id).second) continue;
        ISketchEntity* ent = sketch.entity(id);
        if (!ent) continue;
        sel.targets.push_back(ent);
        if (ent->type() == SketchEntityType::Line) {
            auto* l = static_cast<SketchLine*>(ent);
            if (l->startPoint()) sel.curvePointSet.insert(l->startPoint());
            if (l->endPoint()) sel.curvePointSet.insert(l->endPoint());
        } else if (ent->type() == SketchEntityType::Arc) {
            auto* a = static_cast<SketchArc*>(ent);
            if (a->center()) sel.curvePointSet.insert(a->center());
            if (a->startPoint()) sel.curvePointSet.insert(a->startPoint());
            if (a->endPoint()) sel.curvePointSet.insert(a->endPoint());
        } else if (ent->type() == SketchEntityType::Circle) {
            auto* c = static_cast<SketchCircle*>(ent);
            if (c->center()) sel.curvePointSet.insert(c->center());
        }
    }
    return sel;
}

void cloneTransformedEntities(Sketch& sketch,
                              const EntitySelection& sel,
                              const std::function<Eigen::Vector2d(const Eigen::Vector2d&)>& xform,
                              bool swapArcEndpoints,
                              std::vector<int>& outCreatedIds)
{
    std::unordered_map<const SketchPoint*, SketchPoint*> pointMap;
    auto mapPoint = [&](const SketchPoint* src, bool constr) -> SketchPoint* {
        auto it = pointMap.find(src);
        if (it != pointMap.end()) return it->second;
        const Eigen::Vector2d p = xform(Eigen::Vector2d(src->x(), src->y()));
        SketchPoint* created = sketch.addPoint(p.x(), p.y());
        created->setConstruction(constr);
        pointMap[src] = created;
        return created;
    };

    for (ISketchEntity* ent : sel.targets) {
        const bool constr = ent->isConstruction();
        if (ent->type() == SketchEntityType::Line) {
            auto* l = static_cast<SketchLine*>(ent);
            if (!l->startPoint() || !l->endPoint()) continue;
            SketchLine* nl = sketch.addLine(mapPoint(l->startPoint(), l->startPoint()->isConstruction()),
                                            mapPoint(l->endPoint(), l->endPoint()->isConstruction()));
            nl->setConstruction(constr);
            outCreatedIds.push_back(nl->id());
        } else if (ent->type() == SketchEntityType::Circle) {
            auto* c = static_cast<SketchCircle*>(ent);
            if (!c->center()) continue;
            SketchCircle* nc = sketch.addCircle(mapPoint(c->center(), c->center()->isConstruction()),
                                                c->radius());
            nc->setConstruction(constr);
            outCreatedIds.push_back(nc->id());
        } else if (ent->type() == SketchEntityType::Arc) {
            auto* a = static_cast<SketchArc*>(ent);
            if (!a->center() || !a->startPoint() || !a->endPoint()) continue;
            SketchPoint* cp = mapPoint(a->center(), a->center()->isConstruction());
            SketchPoint* sp = mapPoint(a->startPoint(), a->startPoint()->isConstruction());
            SketchPoint* ep = mapPoint(a->endPoint(), a->endPoint()->isConstruction());
            // Reflection reverses handedness: swap start/end to preserve CCW SketchArc convention
            SketchArc* na = swapArcEndpoints ? sketch.addArc(cp, ep, sp) : sketch.addArc(cp, sp, ep);
            na->setConstruction(constr);
            outCreatedIds.push_back(na->id());
        } else if (ent->type() == SketchEntityType::Point) {
            auto* pt = static_cast<SketchPoint*>(ent);
            if (sel.curvePointSet.count(pt) != 0) continue;
            outCreatedIds.push_back(mapPoint(pt, constr)->id());
        }
    }
}

} // namespace

SketchOpResult SketchFabOps::mirrorEntities2D(Sketch& sketch,
                                              const std::vector<int>& entityIds,
                                              const Eigen::Vector2d& axisP1,
                                              const Eigen::Vector2d& axisP2,
                                              bool copy)
{
    SketchOpResult res;
    if (!finiteVec2(axisP1) || !finiteVec2(axisP2)) { res.errorCode = "ERR_INVALID_AXIS"; return res; }
    const Eigen::Vector2d axisVec = axisP2 - axisP1;
    const double axisLen = axisVec.norm();
    if (!std::isfinite(axisLen) || axisLen <= 1e-6) { res.errorCode = "ERR_INVALID_AXIS"; return res; }
    const Eigen::Vector2d u = axisVec / axisLen;

    const EntitySelection sel = collectUniqueEntities(sketch, entityIds);
    if (sel.targets.empty()) { res.errorCode = "ERR_NO_VALID_ENTITIES"; return res; }

    auto reflectPt = [&](const Eigen::Vector2d& p) -> Eigen::Vector2d {
        const Eigen::Vector2d rel = p - axisP1;
        return axisP1 + 2.0 * rel.dot(u) * u - rel;
    };
    cloneTransformedEntities(sketch, sel, reflectPt, /*swapArcEndpoints=*/true, res.createdEntityIds);
    if (res.createdEntityIds.empty()) { res.errorCode = "ERR_NO_VALID_ENTITIES"; return res; }

    if (!copy) {
        std::vector<SketchPoint*> maybeOrphans(sel.curvePointSet.begin(), sel.curvePointSet.end());
        for (ISketchEntity* ent : sel.targets) {
            if (ent->type() == SketchEntityType::Point &&
                sel.curvePointSet.count(static_cast<SketchPoint*>(ent)) != 0) {
                continue;
            }
            const int eid = ent->id();
            if (sketch.removeEntity(eid)) res.removedEntityIds.push_back(eid);
        }
        for (SketchPoint* pt : maybeOrphans) pruneOrphanSketchPoint(sketch, pt);
    }

    res.success = true;
    return res;
}

SketchOpResult SketchFabOps::linearPattern2D(Sketch& sketch,
                                             const std::vector<int>& entityIds,
                                             const Eigen::Vector2d& step,
                                             int count)
{
    SketchOpResult res;
    if (!finiteVec2(step) || step.norm() <= 1e-6 || count < 2 || count > 500) {
        res.errorCode = "ERR_INVALID_PATTERN";
        return res;
    }

    const EntitySelection sel = collectUniqueEntities(sketch, entityIds);
    if (sel.targets.empty()) { res.errorCode = "ERR_NO_VALID_ENTITIES"; return res; }

    for (int k = 1; k < count; ++k) {
        const Eigen::Vector2d offset = static_cast<double>(k) * step;
        auto translatePt = [offset](const Eigen::Vector2d& p) -> Eigen::Vector2d { return p + offset; };
        cloneTransformedEntities(sketch, sel, translatePt, /*swapArcEndpoints=*/false, res.createdEntityIds);
    }

    res.success = !res.createdEntityIds.empty();
    if (!res.success) res.errorCode = "ERR_NO_VALID_ENTITIES";
    return res;
}

SketchOpResult SketchFabOps::circularPattern2D(Sketch& sketch,
                                               const std::vector<int>& entityIds,
                                               const Eigen::Vector2d& center,
                                               int count,
                                               double totalAngleDeg)
{
    SketchOpResult res;
    if (!finiteVec2(center) || !std::isfinite(totalAngleDeg) ||
        std::abs(totalAngleDeg) <= 1e-4 || count < 2 || count > 500) {
        res.errorCode = "ERR_INVALID_PATTERN";
        return res;
    }

    const EntitySelection sel = collectUniqueEntities(sketch, entityIds);
    if (sel.targets.empty()) { res.errorCode = "ERR_NO_VALID_ENTITIES"; return res; }

    const bool fullCircle = (std::abs(std::abs(totalAngleDeg) - 360.0) <= 1e-6);
    const double stepDeg = fullCircle
        ? (totalAngleDeg / static_cast<double>(count))
        : (totalAngleDeg / static_cast<double>(count - 1));

    for (int k = 1; k < count; ++k) {
        const double ang = static_cast<double>(k) * stepDeg * kPi / 180.0;
        const double ca = std::cos(ang);
        const double sa = std::sin(ang);
        auto rotatePt = [center, ca, sa](const Eigen::Vector2d& p) -> Eigen::Vector2d {
            const Eigen::Vector2d rel = p - center;
            return center + Eigen::Vector2d(ca * rel.x() - sa * rel.y(),
                                            sa * rel.x() + ca * rel.y());
        };
        cloneTransformedEntities(sketch, sel, rotatePt, /*swapArcEndpoints=*/false, res.createdEntityIds);
    }

    res.success = !res.createdEntityIds.empty();
    if (!res.success) res.errorCode = "ERR_NO_VALID_ENTITIES";
    return res;
}

} // namespace TubeCAD::Model
