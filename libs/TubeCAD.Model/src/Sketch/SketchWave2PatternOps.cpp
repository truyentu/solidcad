// libs/TubeCAD.Model/src/Sketch/SketchWave2PatternOps.cpp
// Wave-2 2D Sketch Mirror & Linear/Circular Pattern with Skipped Instances.
#include <TubeCAD/Model/Sketch/SketchWave2Ops.h>

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchRelationOps.h>

#include <cmath>
#include <functional>
#include <unordered_map>
#include <unordered_set>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Model {

namespace {

Eigen::Vector2d ptVec2(const SketchPoint* p) { return Eigen::Vector2d(p->x(), p->y()); }

void collectPatternSeeds(const Sketch& sketch,
                         const std::vector<int>& entityIds,
                         std::vector<ISketchEntity*>& outTargets,
                         std::unordered_set<SketchPoint*>& outCurvePts)
{
    std::unordered_set<int> seen;
    for (int id : entityIds) {
        if (!seen.insert(id).second) continue;
        ISketchEntity* ent = sketch.entity(id);
        if (!ent) continue;
        outTargets.push_back(ent);
        if (ent->type() == SketchEntityType::Line) {
            auto* l = static_cast<SketchLine*>(ent);
            if (l->startPoint()) outCurvePts.insert(l->startPoint());
            if (l->endPoint()) outCurvePts.insert(l->endPoint());
        } else if (ent->type() == SketchEntityType::Arc) {
            auto* a = static_cast<SketchArc*>(ent);
            if (a->center()) outCurvePts.insert(a->center());
            if (a->startPoint()) outCurvePts.insert(a->startPoint());
            if (a->endPoint()) outCurvePts.insert(a->endPoint());
        } else if (ent->type() == SketchEntityType::Circle) {
            auto* c = static_cast<SketchCircle*>(ent);
            if (c->center()) outCurvePts.insert(c->center());
        }
    }
}

void cloneEntitiesWithTransform(
    Sketch& sketch,
    const std::vector<ISketchEntity*>& targets,
    const std::unordered_set<SketchPoint*>& curvePts,
    const std::function<Eigen::Vector2d(const Eigen::Vector2d&)>& xform,
    std::vector<int>& outCreatedIds)
{
    std::unordered_map<const SketchPoint*, SketchPoint*> ptMap;
    auto mapPt = [&](const SketchPoint* src, bool constr) -> SketchPoint* {
        auto it = ptMap.find(src);
        if (it != ptMap.end()) return it->second;
        const Eigen::Vector2d p = xform(Eigen::Vector2d(src->x(), src->y()));
        SketchPoint* np = sketch.addPoint(p.x(), p.y());
        np->setConstruction(constr);
        ptMap[src] = np;
        return np;
    };

    for (ISketchEntity* ent : targets) {
        const bool constr = ent->isConstruction();
        if (ent->type() == SketchEntityType::Line) {
            auto* l = static_cast<SketchLine*>(ent);
            if (!l->startPoint() || !l->endPoint()) continue;
            SketchLine* nl = sketch.addLine(mapPt(l->startPoint(), l->startPoint()->isConstruction()),
                                            mapPt(l->endPoint(), l->endPoint()->isConstruction()));
            nl->setConstruction(constr);
            outCreatedIds.push_back(nl->id());
        } else if (ent->type() == SketchEntityType::Circle) {
            auto* c = static_cast<SketchCircle*>(ent);
            if (!c->center()) continue;
            SketchCircle* nc = sketch.addCircle(mapPt(c->center(), c->center()->isConstruction()),
                                                c->radius());
            nc->setConstruction(constr);
            outCreatedIds.push_back(nc->id());
        } else if (ent->type() == SketchEntityType::Arc) {
            auto* a = static_cast<SketchArc*>(ent);
            if (!a->center() || !a->startPoint() || !a->endPoint()) continue;
            SketchArc* na = sketch.addArc(mapPt(a->center(), a->center()->isConstruction()),
                                          mapPt(a->startPoint(), a->startPoint()->isConstruction()),
                                          mapPt(a->endPoint(), a->endPoint()->isConstruction()));
            na->setConstruction(constr);
            outCreatedIds.push_back(na->id());
        } else if (ent->type() == SketchEntityType::Point) {
            auto* pt = static_cast<SketchPoint*>(ent);
            if (curvePts.count(pt) != 0) continue;
            outCreatedIds.push_back(mapPt(pt, constr)->id());
        }
    }
}

} // namespace

SketchOpResult SketchWave2Ops::mirrorEntitiesAboutLine2D(
    Sketch& sketch,
    const std::vector<int>& entityIds,
    int axisLineId,
    bool copy)
{
    SketchOpResult res;
    ISketchEntity* axisEnt = sketch.entity(axisLineId);
    if (!axisEnt || axisEnt->type() != SketchEntityType::Line) {
        res.errorCode = QStringLiteral("ERR_INVALID_AXIS");
        return res;
    }
    auto* axisLine = static_cast<SketchLine*>(axisEnt);
    if (!axisLine->startPoint() || !axisLine->endPoint()) {
        res.errorCode = QStringLiteral("ERR_INVALID_AXIS");
        return res;
    }

    std::vector<int> filteredIds;
    filteredIds.reserve(entityIds.size());
    for (int id : entityIds) {
        if (id != axisLineId) filteredIds.push_back(id);
    }

    res = SketchFabOps::mirrorEntities2D(
        sketch, filteredIds, ptVec2(axisLine->startPoint()), ptVec2(axisLine->endPoint()), copy);
    if (!res.success || !copy) return res;

    size_t outIdx = 0;
    std::unordered_set<int> seen;
    for (int srcId : filteredIds) {
        if (!seen.insert(srcId).second) continue;
        ISketchEntity* src = sketch.entity(srcId);
        if (!src || src->type() == SketchEntityType::Point) continue;
        if (outIdx < res.createdEntityIds.size()) {
            const int dstId = res.createdEntityIds[outIdx++];
            ISketchEntity* dst = sketch.entity(dstId);
            if (dst && dst->type() == src->type()) {
                if (src->type() == SketchEntityType::Line || src->type() == SketchEntityType::Circle) {
                    SketchRelationOps::applyRelation(sketch, SketchRelationKind::Symmetric, {srcId, dstId, axisLineId});
                } else {
                    sketch.addEqualConstraint(srcId, dstId);
                }
            }
        }
    }
    return res;
}

SketchOpResult SketchWave2Ops::linearPattern2Axis2D(
    Sketch& sketch,
    const std::vector<int>& entityIds,
    const Eigen::Vector2d& dir1Step,
    int count1,
    const Eigen::Vector2d& dir2Step,
    int count2,
    const std::vector<int>& skippedFlatIndices)
{
    SketchOpResult res;
    if (count1 < 1 || count2 < 1 || count1 * count2 < 2 || count1 * count2 > 500) {
        res.errorCode = QStringLiteral("ERR_INVALID_PATTERN");
        return res;
    }
    if ((count1 > 1 && (!dir1Step.allFinite() || dir1Step.norm() <= 1e-6)) ||
        (count2 > 1 && (!dir2Step.allFinite() || dir2Step.norm() <= 1e-6))) {
        res.errorCode = QStringLiteral("ERR_INVALID_PATTERN");
        return res;
    }

    std::vector<ISketchEntity*> targets;
    std::unordered_set<SketchPoint*> curvePts;
    collectPatternSeeds(sketch, entityIds, targets, curvePts);
    if (targets.empty()) {
        res.errorCode = QStringLiteral("ERR_NO_VALID_ENTITIES");
        return res;
    }

    const std::unordered_set<int> skipSet(skippedFlatIndices.begin(), skippedFlatIndices.end());
    for (int j = 0; j < count2; ++j) {
        for (int i = 0; i < count1; ++i) {
            const int flatIdx = j * count1 + i;
            if (flatIdx == 0 || skipSet.count(flatIdx) != 0) continue;
            const Eigen::Vector2d offset = static_cast<double>(i) * dir1Step +
                                           static_cast<double>(j) * dir2Step;
            cloneEntitiesWithTransform(
                sketch, targets, curvePts,
                [offset](const Eigen::Vector2d& p) { return p + offset; },
                res.createdEntityIds);
        }
    }

    res.success = !res.createdEntityIds.empty();
    if (!res.success) res.errorCode = QStringLiteral("ERR_ALL_INSTANCES_SKIPPED");
    return res;
}

SketchOpResult SketchWave2Ops::circularPatternWithSkip2D(
    Sketch& sketch,
    const std::vector<int>& entityIds,
    const Eigen::Vector2d& center,
    int count,
    double totalOrStepAngleDeg,
    bool equalSpacing,
    const std::vector<int>& skippedIndices)
{
    SketchOpResult res;
    if (!center.allFinite() || !std::isfinite(totalOrStepAngleDeg) ||
        std::abs(totalOrStepAngleDeg) <= 1e-4 || count < 2 || count > 500) {
        res.errorCode = QStringLiteral("ERR_INVALID_PATTERN");
        return res;
    }

    std::vector<ISketchEntity*> targets;
    std::unordered_set<SketchPoint*> curvePts;
    collectPatternSeeds(sketch, entityIds, targets, curvePts);
    if (targets.empty()) {
        res.errorCode = QStringLiteral("ERR_NO_VALID_ENTITIES");
        return res;
    }

    const bool fullCircle = equalSpacing && (std::abs(std::abs(totalOrStepAngleDeg) - 360.0) <= 1e-6);
    const double stepDeg = equalSpacing
        ? (fullCircle ? (totalOrStepAngleDeg / static_cast<double>(count))
                      : (totalOrStepAngleDeg / static_cast<double>(count - 1)))
        : totalOrStepAngleDeg;

    const std::unordered_set<int> skipSet(skippedIndices.begin(), skippedIndices.end());
    for (int k = 1; k < count; ++k) {
        if (skipSet.count(k) != 0) continue;
        const double ang = static_cast<double>(k) * stepDeg * M_PI / 180.0;
        const double ca = std::cos(ang), sa = std::sin(ang);
        cloneEntitiesWithTransform(
            sketch, targets, curvePts,
            [center, ca, sa](const Eigen::Vector2d& p) {
                const Eigen::Vector2d rel = p - center;
                return center + Eigen::Vector2d(ca * rel.x() - sa * rel.y(),
                                                sa * rel.x() + ca * rel.y());
            },
            res.createdEntityIds);
    }

    res.success = !res.createdEntityIds.empty();
    if (!res.success) res.errorCode = QStringLiteral("ERR_ALL_INSTANCES_SKIPPED");
    return res;
}

} // namespace TubeCAD::Model
