// libs/TubeCAD.App/tools/sketch/SketchToolState.cpp
// Safe active-sketch snapshot capture, full entity/constraint/dimension restore, and weak-guarded Undo command.

#include "SketchToolState.h"

#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <unordered_map>
#include <utility>
#include <vector>

namespace TubeCAD::App {

SketchSnapshot captureSketchSnapshot(const Model::Sketch& sketch)
{
    SketchSnapshot snap;
    snap.nextEntityId = sketch.nextEntityId();
    snap.nextConstraintId = sketch.nextConstraintId();
    snap.nextDimensionId = sketch.nextDimensionId();
    snap.constraints = sketch.constraints();
    snap.dimensions = sketch.dimensions();

    for (const auto* pt : sketch.points()) {
        if (pt) snap.points.push_back({pt->id(), pt->x(), pt->y(), pt->isConstruction()});
    }
    for (const auto* ln : sketch.lines()) {
        if (ln && ln->startPoint() && ln->endPoint()) {
            snap.lines.push_back({ln->id(), ln->startPoint()->id(), ln->endPoint()->id(), ln->isConstruction()});
        }
    }
    for (const auto* ci : sketch.circles()) {
        if (ci && ci->center()) {
            snap.circles.push_back({ci->id(), ci->center()->id(), ci->radius(), ci->isConstruction()});
        }
    }
    for (const auto* ar : sketch.arcs()) {
        if (ar && ar->center() && ar->startPoint() && ar->endPoint()) {
            snap.arcs.push_back({ar->id(), ar->center()->id(), ar->startPoint()->id(), ar->endPoint()->id(), ar->isConstruction()});
        }
    }
    return snap;
}

void restoreSketchSnapshot(Model::Sketch& sketch, const SketchSnapshot& snap)
{
    std::vector<int> dimIds;
    for (const auto& d : sketch.dimensions()) dimIds.push_back(d.id);
    for (int id : dimIds) sketch.removeDimension(id);

    std::vector<int> conIds;
    for (const auto& c : sketch.constraints()) conIds.push_back(c.id);
    for (int id : conIds) sketch.removeConstraint(id);

    std::vector<int> nonPointIds;
    std::vector<int> pointIds;
    for (const auto* ent : sketch.entities()) {
        if (!ent) continue;
        if (ent->type() == Model::SketchEntityType::Point) pointIds.push_back(ent->id());
        else nonPointIds.push_back(ent->id());
    }
    for (int id : nonPointIds) sketch.removeEntity(id);
    for (int id : pointIds) sketch.removeEntity(id);

    std::unordered_map<int, Model::SketchPoint*> ptById;
    ptById.reserve(snap.points.size());
    for (const auto& p : snap.points) {
        if (auto* pt = sketch.addPointWithId(p.id, p.x, p.y, p.construction)) {
            ptById[p.id] = pt;
        }
    }
    for (const auto& l : snap.lines) {
        const auto sIt = ptById.find(l.startId);
        const auto eIt = ptById.find(l.endId);
        if (sIt != ptById.end() && eIt != ptById.end()) {
            sketch.addLineWithId(l.id, sIt->second, eIt->second, l.construction);
        }
    }
    for (const auto& c : snap.circles) {
        if (const auto cIt = ptById.find(c.centerId); cIt != ptById.end()) {
            sketch.addCircleWithId(c.id, cIt->second, c.radius, c.construction);
        }
    }
    for (const auto& a : snap.arcs) {
        const auto cIt = ptById.find(a.centerId);
        const auto sIt = ptById.find(a.startId);
        const auto eIt = ptById.find(a.endId);
        if (cIt != ptById.end() && sIt != ptById.end() && eIt != ptById.end()) {
            sketch.addArcWithId(a.id, cIt->second, sIt->second, eIt->second, a.construction);
        }
    }
    for (const auto& rec : snap.constraints) sketch.addConstraintRecord(rec);
    for (const auto& dim : snap.dimensions) sketch.addDimensionInfo(dim);
    sketch.setNextIds(snap.nextEntityId, snap.nextConstraintId, snap.nextDimensionId);
    sketch.solve();
    sketch.setDirty(true);
}

SketchEntitiesUndoCommand::SketchEntitiesUndoCommand(std::weak_ptr<SketchToolState> state,
                                                     int expectedSketchId,
                                                     SketchSnapshot before,
                                                     SketchSnapshot after,
                                                     const QString& text,
                                                     bool alreadyApplied)
    : QUndoCommand(text)
    , m_state(std::move(state))
    , m_expectedSketchId(expectedSketchId)
    , m_before(std::move(before))
    , m_after(std::move(after))
    , m_alreadyApplied(alreadyApplied)
{
}

void SketchEntitiesUndoCommand::redo()
{
    if (m_alreadyApplied) {
        m_alreadyApplied = false;
        auto state = m_state.lock();
        if (!state || !state->partDocument || m_expectedSketchId < 0) return;
        if (auto* sketch = state->partDocument->sketch(m_expectedSketchId)) {
            sketch->solve();
            sketch->setDirty(true);
            state->partDocument->markDirty(m_expectedSketchId);
            state->notifySketchModified(m_expectedSketchId);
        }
        return;
    }
    applySnapshot(m_after);
}

void SketchEntitiesUndoCommand::undo()
{
    m_alreadyApplied = false;
    applySnapshot(m_before);
}

void SketchEntitiesUndoCommand::applySnapshot(const SketchSnapshot& snap)
{
    auto state = m_state.lock();
    if (!state || !state->partDocument || m_expectedSketchId < 0) return;
    Model::Sketch* sketch = state->partDocument->sketch(m_expectedSketchId);
    if (!sketch) return;
    restoreSketchSnapshot(*sketch, snap);
    state->partDocument->markDirty(m_expectedSketchId);
    state->notifySketchModified(m_expectedSketchId);
}

} // namespace TubeCAD::App
