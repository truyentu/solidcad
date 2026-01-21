// libs/TubeCAD.Model/src/Sketch/Sketch.cpp
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>

namespace TubeCAD::Model {

Sketch::Sketch(int id, const Geometry::Plane& plane)
    : m_id(id)
    , m_plane(plane)
    , m_solver(std::make_unique<Solver::SketchSolver>())
{
    m_name = QString("Sketch%1").arg(id);
}

Sketch::~Sketch() = default;

std::vector<int> Sketch::dependencies() const {
    // Sketch depends on its plane reference (if any)
    return {};
}

bool Sketch::recompute() {
    if (!m_isDirty) return true;

    bool result = solve();
    m_isDirty = false;
    return result;
}

bool Sketch::isValid() const {
    return m_errorMessage.isEmpty();
}

void Sketch::setPlane(const Geometry::Plane& plane) {
    m_plane = plane;
    m_isDirty = true;
}

// === Entity Creation ===

SketchPoint* Sketch::addPoint(double x, double y) {
    int entityId = m_nextEntityId++;
    auto point = std::make_unique<SketchPoint>(this, entityId, x, y);

    // Register with solver
    int solverId = m_solver->addPoint(x, y);
    point->setSolverEntityId(solverId);

    SketchPoint* ptr = point.get();
    m_entities.push_back(std::move(point));
    m_isDirty = true;
    return ptr;
}

SketchLine* Sketch::addLine(SketchPoint* start, SketchPoint* end) {
    int entityId = m_nextEntityId++;
    auto line = std::make_unique<SketchLine>(this, entityId, start, end);

    // Register with solver
    int solverId = m_solver->addLine(start->solverEntityId(), end->solverEntityId());
    line->setSolverEntityId(solverId);

    SketchLine* ptr = line.get();
    m_entities.push_back(std::move(line));
    m_isDirty = true;
    return ptr;
}

SketchLine* Sketch::addLine(double x1, double y1, double x2, double y2) {
    SketchPoint* p1 = addPoint(x1, y1);
    SketchPoint* p2 = addPoint(x2, y2);
    return addLine(p1, p2);
}

SketchCircle* Sketch::addCircle(SketchPoint* center, double radius) {
    int entityId = m_nextEntityId++;
    auto circle = std::make_unique<SketchCircle>(this, entityId, center, radius);

    // Register with solver
    int solverId = m_solver->addCircle(center->solverEntityId(), radius);
    circle->setSolverEntityId(solverId);

    SketchCircle* ptr = circle.get();
    m_entities.push_back(std::move(circle));
    m_isDirty = true;
    return ptr;
}

SketchCircle* Sketch::addCircle(double cx, double cy, double radius) {
    SketchPoint* center = addPoint(cx, cy);
    return addCircle(center, radius);
}

SketchArc* Sketch::addArc(SketchPoint* center, SketchPoint* start, SketchPoint* end) {
    int entityId = m_nextEntityId++;
    auto arc = std::make_unique<SketchArc>(this, entityId, center, start, end);

    // Register with solver
    int solverId = m_solver->addArc(center->solverEntityId(),
                                     start->solverEntityId(),
                                     end->solverEntityId());
    arc->setSolverEntityId(solverId);

    SketchArc* ptr = arc.get();
    m_entities.push_back(std::move(arc));
    m_isDirty = true;
    return ptr;
}

// === Entity Management ===

bool Sketch::removeEntity(int entityId) {
    for (auto it = m_entities.begin(); it != m_entities.end(); ++it) {
        if ((*it)->id() == entityId) {
            m_solver->removeEntity((*it)->id());
            m_entities.erase(it);
            m_isDirty = true;
            return true;
        }
    }
    return false;
}

ISketchEntity* Sketch::entity(int id) const {
    for (const auto& e : m_entities) {
        if (e->id() == id) return e.get();
    }
    return nullptr;
}

std::vector<ISketchEntity*> Sketch::entities() const {
    std::vector<ISketchEntity*> result;
    result.reserve(m_entities.size());
    for (const auto& e : m_entities) {
        result.push_back(e.get());
    }
    return result;
}

std::vector<SketchPoint*> Sketch::points() const {
    std::vector<SketchPoint*> result;
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Point) {
            result.push_back(static_cast<SketchPoint*>(e.get()));
        }
    }
    return result;
}

std::vector<SketchLine*> Sketch::lines() const {
    std::vector<SketchLine*> result;
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Line) {
            result.push_back(static_cast<SketchLine*>(e.get()));
        }
    }
    return result;
}

std::vector<SketchCircle*> Sketch::circles() const {
    std::vector<SketchCircle*> result;
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Circle) {
            result.push_back(static_cast<SketchCircle*>(e.get()));
        }
    }
    return result;
}

std::vector<SketchArc*> Sketch::arcs() const {
    std::vector<SketchArc*> result;
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Arc) {
            result.push_back(static_cast<SketchArc*>(e.get()));
        }
    }
    return result;
}

// === Constraints ===

int Sketch::addCoincidentConstraint(int entity1, int entity2) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Coincident, entity1, entity2);
    return id;
}

int Sketch::addHorizontalConstraint(int lineId) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Horizontal, lineId);
    return id;
}

int Sketch::addVerticalConstraint(int lineId) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Vertical, lineId);
    return id;
}

int Sketch::addPerpendicularConstraint(int line1, int line2) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Perpendicular, line1, line2);
    return id;
}

int Sketch::addParallelConstraint(int line1, int line2) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Parallel, line1, line2);
    return id;
}

int Sketch::addEqualConstraint(int entity1, int entity2) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Equal, entity1, entity2);
    return id;
}

int Sketch::addFixedConstraint(int pointId) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Fixed, pointId);
    return id;
}

int Sketch::addDistanceConstraint(int entity1, int entity2, double distance) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Distance, entity1, entity2, distance);
    return id;
}

int Sketch::addAngleConstraint(int line1, int line2, double angle) {
    int id = m_nextConstraintId++;
    m_solver->addConstraint(Solver::ConstraintType::Angle, line1, line2, angle);
    return id;
}

bool Sketch::removeConstraint(int constraintId) {
    m_solver->removeConstraint(constraintId);
    return true;
}

// === Solving ===

bool Sketch::solve() {
    auto result = m_solver->solve();

    if (!result.solved) {
        m_errorMessage = QString::fromStdString(result.message);
        return false;
    }

    // Update point positions from solver
    for (const auto& e : m_entities) {
        if (e->type() == SketchEntityType::Point) {
            auto* point = static_cast<SketchPoint*>(e.get());
            auto pos = m_solver->getPoint(point->solverEntityId());
            point->setPosition(pos.x(), pos.y());
        }
    }

    m_errorMessage.clear();
    return true;
}

int Sketch::degreesOfFreedom() const {
    return m_solver->degreesOfFreedom();
}

bool Sketch::isClosed() const {
    // TODO: Implement proper closed profile detection
    return false;
}

} // namespace TubeCAD::Model
