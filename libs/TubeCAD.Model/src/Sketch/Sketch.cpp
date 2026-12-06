// libs/TubeCAD.Model/src/Sketch/Sketch.cpp
// 2D Parametric Sketch with Two-Stage 2-Hop SolveSpace Conflict Diagnostics (Stage 2B — Layer 2).
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>

#include <QStringList>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>

#include <algorithm>
#include <climits>
#include <cmath>
#include <set>

namespace TubeCAD::Model {

namespace {
bool allocateSafeId(int& id, int& counter)
{
    if (id >= INT_MAX) return false;
    if (id <= 0) {
        if (counter >= INT_MAX) return false;
        id = counter++;
    }
    if (id < INT_MAX && id >= counter) counter = id + 1;
    return true;
}

template <typename T>
std::vector<T*> collectEntitiesByType(const std::vector<std::unique_ptr<ISketchEntity>>& all, SketchEntityType type)
{
    std::vector<T*> out;
    for (const auto& e : all) {
        if (e->type() == type) out.push_back(static_cast<T*>(e.get()));
    }
    return out;
}
} // namespace

Sketch::Sketch(int id, const Geometry::Plane& plane)
    : m_id(id), m_plane(plane), m_solver(std::make_unique<Solver::SketchSolver>())
{
    m_name = QStringLiteral("Sketch%1").arg(id);
}

Sketch::~Sketch() = default;

std::vector<int> Sketch::dependencies() const
{
    if (m_hostSupport.kind == SketchHostKind::SolidFace && m_hostSupport.hostFeatureId > 0) {
        return {m_hostSupport.hostFeatureId};
    }
    if (m_hostSupport.kind == SketchHostKind::ReferencePlane && m_document && m_hostSupport.referencePlaneId > 0) {
        if (const int ownerFid = m_document->findReferencePlaneFeatureId(m_hostSupport.referencePlaneId); ownerFid > 0) {
            return {ownerFid};
        }
    }
    return {};
}

bool Sketch::recompute()
{
    if (!m_isDirty) return m_hostSupportState == TopoRefState::Valid && m_errorMessage.isEmpty();
    if (m_hostSupport.isParametric()) {
        Geometry::Plane updatedPlane = m_plane;
        const auto hostRes = SketchHostSupportOps::evaluateHostPlane(m_hostSupport, m_document, updatedPlane);
        m_hostSupportState = hostRes.state;
        if (hostRes.state != TopoRefState::Valid) {
            m_errorMessage = hostRes.diagnostic;
            m_isDirty = false;
            return false;
        }
        m_plane = updatedPlane;
    } else {
        m_hostSupportState = TopoRefState::Valid;
    }
    const bool result = solve();
    m_isDirty = false;
    return result;
}

bool Sketch::isValid() const
{
    return m_hostSupportState == TopoRefState::Valid &&
           m_conflictingConstraintIds.empty() &&
           m_errorMessage.isEmpty();
}

void Sketch::setPlane(const Geometry::Plane& plane) { m_plane = plane; m_isDirty = true; }
void Sketch::setHostSupport(const SketchHostSupport& support) { m_hostSupport = support; m_hostSupportState = TopoRefState::Valid; m_isDirty = true; }
void Sketch::clearHostSupport() { m_hostSupport = SketchHostSupport{}; m_hostSupportState = TopoRefState::Valid; m_errorMessage.clear(); m_isDirty = true; }

void Sketch::clearEntitiesAndConstraints()
{
    m_entities.clear();
    m_constraints.clear();
    m_constraintSolverIds.clear();
    m_conflictingConstraintIds.clear();
    m_dimensions.clear();
    if (m_solver) m_solver->clear();
    m_nextEntityId = 1;
    m_nextConstraintId = 1;
    m_nextDimensionId = 1;
    m_lastSolverStatus = Solver::ConstraintResult::Status::OK;
    m_lastUsedSecondStage = false;
    m_errorMessage.clear();
    m_isDirty = true;
}

// === Entity Creation ===

SketchPoint* Sketch::addPoint(double x, double y) { return addPointWithId(0, x, y, false); }
SketchLine* Sketch::addLine(SketchPoint* start, SketchPoint* end) { return addLineWithId(0, start, end, false); }
SketchLine* Sketch::addLine(double x1, double y1, double x2, double y2) { return addLine(addPoint(x1, y1), addPoint(x2, y2)); }
SketchCircle* Sketch::addCircle(SketchPoint* center, double radius) { return addCircleWithId(0, center, radius, false); }
SketchCircle* Sketch::addCircle(double cx, double cy, double radius) { return addCircle(addPoint(cx, cy), radius); }
SketchArc* Sketch::addArc(SketchPoint* center, SketchPoint* start, SketchPoint* end) { return addArcWithId(0, center, start, end, false); }

SketchPoint* Sketch::addPointWithId(int id, double x, double y, bool construction)
{
    if (!allocateSafeId(id, m_nextEntityId)) return nullptr;
    auto point = std::make_unique<SketchPoint>(this, id, x, y);
    point->setConstruction(construction);
    point->setSolverEntityId(m_solver->addPoint(x, y));
    SketchPoint* ptr = point.get();
    m_entities.push_back(std::move(point));
    m_isDirty = true;
    return ptr;
}

SketchLine* Sketch::addLineWithId(int id, SketchPoint* start, SketchPoint* end, bool construction)
{
    if (!start || !end || !allocateSafeId(id, m_nextEntityId)) return nullptr;
    auto line = std::make_unique<SketchLine>(this, id, start, end);
    line->setConstruction(construction);
    line->setSolverEntityId(m_solver->addLine(start->solverEntityId(), end->solverEntityId()));
    SketchLine* ptr = line.get();
    m_entities.push_back(std::move(line));
    m_isDirty = true;
    return ptr;
}

SketchCircle* Sketch::addCircleWithId(int id, SketchPoint* center, double radius, bool construction)
{
    if (!center || !allocateSafeId(id, m_nextEntityId)) return nullptr;
    auto circle = std::make_unique<SketchCircle>(this, id, center, radius);
    circle->setConstruction(construction);
    circle->setSolverEntityId(m_solver->addCircle(center->solverEntityId(), radius));
    SketchCircle* ptr = circle.get();
    m_entities.push_back(std::move(circle));
    m_isDirty = true;
    return ptr;
}

SketchArc* Sketch::addArcWithId(int id, SketchPoint* center, SketchPoint* start, SketchPoint* end, bool construction)
{
    if (!center || !start || !end || !allocateSafeId(id, m_nextEntityId)) return nullptr;
    auto arc = std::make_unique<SketchArc>(this, id, center, start, end);
    arc->setConstruction(construction);
    arc->setSolverEntityId(m_solver->addArc(center->solverEntityId(), start->solverEntityId(), end->solverEntityId()));
    SketchArc* ptr = arc.get();
    m_entities.push_back(std::move(arc));
    m_isDirty = true;
    return ptr;
}

// === Entity Management ===

bool Sketch::removeEntity(int entityId)
{
    for (auto it = m_entities.begin(); it != m_entities.end(); ++it) {
        if ((*it)->id() != entityId) continue;
        std::vector<int> orphanConstraintIds;
        m_dimensions.erase(
            std::remove_if(m_dimensions.begin(), m_dimensions.end(),
                [entityId, &orphanConstraintIds](const DimensionInfo& d) {
                    if (d.entity1Id == entityId || d.entity2Id == entityId) {
                        if (d.constraintId >= 0) orphanConstraintIds.push_back(d.constraintId);
                        return true;
                    }
                    return false;
                }),
            m_dimensions.end());
        for (int cid : orphanConstraintIds) removeConstraint(cid);

        m_constraints.erase(
            std::remove_if(m_constraints.begin(), m_constraints.end(),
                [this, entityId](const SketchConstraintRecord& c) {
                    if (c.entity1Id == entityId || c.entity2Id == entityId || c.entity3Id == entityId) {
                        const auto sit = m_constraintSolverIds.find(c.id);
                        if (sit != m_constraintSolverIds.end()) {
                            if (m_solver) m_solver->removeConstraint(sit->second);
                            m_constraintSolverIds.erase(sit);
                        }
                        return true;
                    }
                    return false;
                }),
            m_constraints.end());

        const int solverId = resolveSolverEntityId(entityId);
        if (solverId >= 0 && m_solver) m_solver->removeEntity(solverId);
        m_entities.erase(it);
        m_conflictingConstraintIds.clear();
        m_isDirty = true;
        return true;
    }
    return false;
}

ISketchEntity* Sketch::entity(int id) const
{
    for (const auto& e : m_entities) { if (e->id() == id) return e.get(); }
    return nullptr;
}

std::vector<ISketchEntity*> Sketch::entities() const
{
    std::vector<ISketchEntity*> result;
    result.reserve(m_entities.size());
    for (const auto& e : m_entities) result.push_back(e.get());
    return result;
}

std::vector<SketchPoint*> Sketch::points() const { return collectEntitiesByType<SketchPoint>(m_entities, SketchEntityType::Point); }
std::vector<SketchLine*> Sketch::lines() const { return collectEntitiesByType<SketchLine>(m_entities, SketchEntityType::Line); }
std::vector<SketchCircle*> Sketch::circles() const { return collectEntitiesByType<SketchCircle>(m_entities, SketchEntityType::Circle); }
std::vector<SketchArc*> Sketch::arcs() const { return collectEntitiesByType<SketchArc>(m_entities, SketchEntityType::Arc); }

// === Constraints ===

int Sketch::resolveSolverEntityId(int entityId) const
{
    if (entityId < 0) return -1;
    ISketchEntity* ent = entity(entityId);
    if (!ent) return -1;
    switch (ent->type()) {
        case SketchEntityType::Point:  return static_cast<SketchPoint*>(ent)->solverEntityId();
        case SketchEntityType::Line:   return static_cast<SketchLine*>(ent)->solverEntityId();
        case SketchEntityType::Circle: return static_cast<SketchCircle*>(ent)->solverEntityId();
        case SketchEntityType::Arc:    return static_cast<SketchArc*>(ent)->solverEntityId();
        default: return -1;
    }
}

int Sketch::recordConstraint(Solver::ConstraintType type, int entity1Id, int entity2Id, double value,
                             int forcedId, int entity3Id, int flags)
{
    if (!m_solver || !std::isfinite(value)) return -1;
    const int s1 = resolveSolverEntityId(entity1Id);
    const int s2 = (entity2Id >= 0) ? resolveSolverEntityId(entity2Id) : -1;
    const int s3 = (entity3Id >= 0) ? resolveSolverEntityId(entity3Id) : -1;
    if (s1 < 0 || (entity2Id >= 0 && s2 < 0) || (entity3Id >= 0 && s3 < 0)) return -1;
    if (forcedId > 0) {
        if (forcedId >= INT_MAX || m_constraintSolverIds.count(forcedId) != 0) return -1;
        for (const auto& c : m_constraints) { if (c.id == forcedId) return -1; }
    } else if (m_nextConstraintId >= INT_MAX) {
        return -1;
    }
    if (type == Solver::ConstraintType::Radius || type == Solver::ConstraintType::Diameter) {
        auto* ent = entity(entity1Id);
        if (!ent || (ent->type() != SketchEntityType::Circle && ent->type() != SketchEntityType::Arc)) return -1;
    }
    const int solverId = m_solver->addConstraint3(type, s1, s2, s3, value, flags);
    if (solverId <= 0) return -1;
    int id = forcedId;
    if (!allocateSafeId(id, m_nextConstraintId)) { m_solver->removeConstraint(solverId); return -1; }
    m_constraints.push_back({id, type, entity1Id, entity2Id, value, entity3Id, flags});
    m_constraintSolverIds[id] = solverId;
    if (auto* e1 = entity(entity1Id)) e1->addConstraint(id);
    if (auto* e2 = entity(entity2Id)) e2->addConstraint(id);
    if (auto* e3 = entity(entity3Id)) e3->addConstraint(id);
    m_isDirty = true;
    return id;
}

int Sketch::addCoincidentConstraint(int entity1, int entity2) { return recordConstraint(Solver::ConstraintType::Coincident, entity1, entity2); }
int Sketch::addHorizontalConstraint(int lineId) { return recordConstraint(Solver::ConstraintType::Horizontal, lineId); }
int Sketch::addVerticalConstraint(int lineId) { return recordConstraint(Solver::ConstraintType::Vertical, lineId); }
int Sketch::addPerpendicularConstraint(int line1, int line2) { return recordConstraint(Solver::ConstraintType::Perpendicular, line1, line2); }
int Sketch::addParallelConstraint(int line1, int line2) { return recordConstraint(Solver::ConstraintType::Parallel, line1, line2); }
int Sketch::addEqualConstraint(int entity1, int entity2) { return recordConstraint(Solver::ConstraintType::Equal, entity1, entity2); }
int Sketch::addFixedConstraint(int pointId) { return recordConstraint(Solver::ConstraintType::Fixed, pointId); }
int Sketch::addDistanceConstraint(int entity1, int entity2, double distance) { return recordConstraint(Solver::ConstraintType::Distance, entity1, entity2, distance); }
int Sketch::addAngleConstraint(int line1, int line2, double angle) { return recordConstraint(Solver::ConstraintType::Angle, line1, line2, angle); }
int Sketch::addRadiusConstraint(int circleOrArcId, double radius) { return recordConstraint(Solver::ConstraintType::Radius, circleOrArcId, -1, radius); }
int Sketch::addTangentConstraint(int entity1, int entity2) { return recordConstraint(Solver::ConstraintType::Tangent, entity1, entity2); }
int Sketch::addHorizontalDistanceConstraint(int e1, int e2, double d, int flags) { return recordConstraint(Solver::ConstraintType::HorizontalDistance, e1, e2, d, -1, -1, flags); }
int Sketch::addVerticalDistanceConstraint(int e1, int e2, double d, int flags) { return recordConstraint(Solver::ConstraintType::VerticalDistance, e1, e2, d, -1, -1, flags); }
int Sketch::addSymmetricConstraint(int p1, int p2, int axisLine) { return recordConstraint(Solver::ConstraintType::Symmetric, p1, p2, 0.0, -1, axisLine, 0); }
int Sketch::addCollinearConstraint(int l1, int l2) { return recordConstraint(Solver::ConstraintType::Collinear, l1, l2); }
int Sketch::addConcentricConstraint(int e1, int e2) { return recordConstraint(Solver::ConstraintType::Concentric, e1, e2); }
int Sketch::addMidpointConstraint(int ptId, int lnId) { return recordConstraint(Solver::ConstraintType::PointOnLine, ptId, lnId, 0.5); }
int Sketch::addPointOnLineConstraint(int ptId, int lnId) { return recordConstraint(Solver::ConstraintType::PointOnLine, ptId, lnId, 0.0); }
int Sketch::addPointOnCircleConstraint(int ptId, int crId) { return recordConstraint(Solver::ConstraintType::PointOnCircle, ptId, crId, 0.0); }

int Sketch::addConstraintRecord(const SketchConstraintRecord& record)
{
    return recordConstraint(record.type, record.entity1Id, record.entity2Id, record.value, record.id, record.entity3Id, record.flags);
}

const SketchConstraintRecord* Sketch::constraint(int constraintId) const
{
    for (const auto& c : m_constraints) {
        if (c.id == constraintId) return &c;
    }
    return nullptr;
}

bool Sketch::updateConstraintValue(int constraintId, double newValue)
{
    if (!m_solver || !std::isfinite(newValue)) return false;
    auto mapIt = m_constraintSolverIds.find(constraintId);
    if (mapIt == m_constraintSolverIds.end()) return false;

    for (auto& rec : m_constraints) {
        if (rec.id != constraintId) continue;
        const int s1 = resolveSolverEntityId(rec.entity1Id);
        const int s2 = (rec.entity2Id >= 0) ? resolveSolverEntityId(rec.entity2Id) : -1;
        const int s3 = (rec.entity3Id >= 0) ? resolveSolverEntityId(rec.entity3Id) : -1;
        if (s1 < 0 || (rec.entity2Id >= 0 && s2 < 0) || (rec.entity3Id >= 0 && s3 < 0)) return false;

        m_solver->removeConstraint(mapIt->second);
        const int newSolverId = m_solver->addConstraint3(rec.type, s1, s2, s3, newValue, rec.flags);
        if (newSolverId <= 0) return false;
        mapIt->second = newSolverId;
        rec.value = newValue;
        m_isDirty = true;
        return true;
    }
    return false;
}

void Sketch::addDimensionInfo(const DimensionInfo& dim)
{
    m_dimensions.push_back(dim);
    if (dim.id >= m_nextDimensionId && dim.id < INT_MAX) m_nextDimensionId = dim.id + 1;
}

void Sketch::setNextIds(int nextEntity, int nextConstraint, int nextDim)
{
    m_nextEntityId = std::max(m_nextEntityId, std::max(1, nextEntity));
    m_nextConstraintId = std::max(m_nextConstraintId, std::max(1, nextConstraint));
    m_nextDimensionId = std::max(m_nextDimensionId, std::max(1, nextDim));
}

void Sketch::forceSetNextIds(int nextEntity, int nextConstraint, int nextDim)
{
    m_nextEntityId = std::max(1, nextEntity);
    m_nextConstraintId = std::max(1, nextConstraint);
    m_nextDimensionId = std::max(1, nextDim);
}

void Sketch::setCircleRadius(int circleId, double radius)
{
    if (!std::isfinite(radius) || radius <= 0.0) return;
    if (auto* cir = dynamic_cast<SketchCircle*>(entity(circleId))) {
        cir->setRadius(radius);
        if (m_solver && cir->solverEntityId() >= 0) {
            m_solver->setRadius(cir->solverEntityId(), radius);
        }
        m_isDirty = true;
    }
}

bool Sketch::removeConstraint(int constraintId)
{
    const auto mapIt = m_constraintSolverIds.find(constraintId);
    if (mapIt == m_constraintSolverIds.end()) return false;
    const int solverId = mapIt->second;
    m_constraintSolverIds.erase(mapIt);
    if (m_solver) m_solver->removeConstraint(solverId);
    for (auto it = m_constraints.begin(); it != m_constraints.end(); ++it) {
        if (it->id == constraintId) {
            if (auto* e1 = entity(it->entity1Id)) e1->removeConstraint(constraintId);
            if (auto* e2 = entity(it->entity2Id)) e2->removeConstraint(constraintId);
            if (auto* e3 = entity(it->entity3Id)) e3->removeConstraint(constraintId);
            m_constraints.erase(it);
            break;
        }
    }
    m_conflictingConstraintIds.erase(
        std::remove(m_conflictingConstraintIds.begin(), m_conflictingConstraintIds.end(), constraintId),
        m_conflictingConstraintIds.end());
    m_isDirty = true;
    return true;
}

// === Solving & 2nd-Hop Conflict Mapping ===

bool Sketch::solve()
{
    const auto result = m_solver->solve();
    m_lastSolverStatus = result.status;
    m_lastUsedSecondStage = result.usedSecondStageDiagnosis;
    m_conflictingConstraintIds.clear();

    if (!result.solved) {
        if (!result.conflictingConstraintIds.empty()) {
            // 2nd hop: solverConstraintId -> SketchConstraintRecord::id (deduplicated & sorted)
            std::unordered_map<int, int> solverToSketchCid;
            solverToSketchCid.reserve(m_constraintSolverIds.size());
            for (const auto& [sketchCid, solverCid] : m_constraintSolverIds) {
                solverToSketchCid[solverCid] = sketchCid;
            }
            std::set<int> uniqueSketchCids;
            for (int solverCid : result.conflictingConstraintIds) {
                auto it = solverToSketchCid.find(solverCid);
                if (it != solverToSketchCid.end()) {
                    uniqueSketchCids.insert(it->second);
                }
            }
            m_conflictingConstraintIds.assign(uniqueSketchCids.begin(), uniqueSketchCids.end());
        }

        if (!m_conflictingConstraintIds.empty()) {
            QStringList idStrs;
            for (int cid : m_conflictingConstraintIds) idStrs << QStringLiteral("#%1").arg(cid);
            m_errorMessage = QStringLiteral("ERR_SKETCH_CONFLICT: %1 (Conflicting constraint(s): %2)")
                .arg(QString::fromStdString(result.message), idStrs.join(QStringLiteral(", ")));
        } else {
            m_errorMessage = QString::fromStdString(result.message);
        }
        return false;
    }

    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Point) {
            auto* point = static_cast<SketchPoint*>(e.get());
            const auto pos = m_solver->getPoint(point->solverEntityId());
            point->setPosition(pos.x(), pos.y());
        } else if (e->type() == SketchEntityType::Circle) {
            auto* circle = static_cast<SketchCircle*>(e.get());
            const double r = m_solver->getCircleRadius(circle->solverEntityId());
            if (std::isfinite(r) && r > 1e-9) circle->setRadius(r);
        }
    }
    m_errorMessage.clear();
    return true;
}

int Sketch::degreesOfFreedom() const { return m_solver->degreesOfFreedom(); }

void Sketch::setPointPosition(int pointId, double x, double y)
{
    if (auto* pt = dynamic_cast<SketchPoint*>(entity(pointId))) {
        pt->setPosition(x, y);
        if (m_solver) m_solver->setPoint(pt->solverEntityId(), x, y);
        m_isDirty = true;
    }
}

// === Geometry Output ===

bool Sketch::isClosed() const { return !ClosedProfileFinder::findProfiles(*this).empty(); }
std::vector<SketchProfile> Sketch::closedProfiles() const { return ClosedProfileFinder::findProfiles(*this); }
std::vector<SketchPoint*> Sketch::openEndpoints() const { return ClosedProfileFinder::findOpenEndpoints(*this); }
bool Sketch::hasSelfIntersections() const { return ClosedProfileFinder::hasSelfIntersections(*this); }

TopoDS_Wire Sketch::toWire() const
{
    const auto profiles = ClosedProfileFinder::findProfiles(*this);
    if (!profiles.empty()) {
        const TopoDS_Wire outer = SketchWireBuilder::buildWireFromEdges(m_plane, profiles[0].outerEdges);
        if (!outer.IsNull()) return outer;
    }
    return SketchWireBuilder::buildRawWire(*this);
}

TopoDS_Face Sketch::toFace() const { return toFace(0); }

TopoDS_Face Sketch::toFace(int profileIndex) const
{
    if (profileIndex < 0) return TopoDS_Face();
    const auto profiles = ClosedProfileFinder::findProfiles(*this);
    if (static_cast<std::size_t>(profileIndex) >= profiles.size()) return TopoDS_Face();
    return SketchWireBuilder::buildFaceFromProfile(m_plane, profiles[static_cast<std::size_t>(profileIndex)]);
}

TopoDS_Face Sketch::toFaceForProfile(int profileIndex) const { return toFace(profileIndex); }
std::vector<TopoDS_Face> Sketch::toFaces() const { return SketchWireBuilder::buildAllFaces(*this); }

} // namespace TubeCAD::Model
