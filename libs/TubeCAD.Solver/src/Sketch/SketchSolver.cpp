// libs/TubeCAD.Solver/src/Sketch/SketchSolver.cpp
#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <unordered_map>
#include <cmath>

#ifdef TUBECAD_HAS_SOLVESPACE
#include <slvs.h>
#endif

namespace TubeCAD::Solver {

// ============================================================================
// Stub Implementation (when SolveSpace is not available)
// ============================================================================

struct EntityData {
    EntityType type;
    double x = 0, y = 0;      // For points
    double radius = 0;        // For circles/arcs
    int ref1 = -1, ref2 = -1, ref3 = -1; // References to other entities
};

struct ConstraintData {
    ConstraintType type;
    int entity1 = -1;
    int entity2 = -1;
    double value = 0;
};

class SketchSolver::Impl {
public:
    std::unordered_map<int, EntityData> entities;
    std::unordered_map<int, ConstraintData> constraints;
    int nextEntityId = 1;
    int nextConstraintId = 1;
    int dof = 0;

#ifdef TUBECAD_HAS_SOLVESPACE
    Slvs_System sys;
    bool systemDirty = true;
#endif

    Impl() {
#ifdef TUBECAD_HAS_SOLVESPACE
        memset(&sys, 0, sizeof(sys));
#endif
    }

    ~Impl() {
#ifdef TUBECAD_HAS_SOLVESPACE
        if (sys.param) free(sys.param);
        if (sys.entity) free(sys.entity);
        if (sys.constraint) free(sys.constraint);
#endif
    }
};

SketchSolver::SketchSolver() : m_impl(std::make_unique<Impl>()) {}

SketchSolver::~SketchSolver() = default;

SketchSolver::SketchSolver(SketchSolver&&) noexcept = default;
SketchSolver& SketchSolver::operator=(SketchSolver&&) noexcept = default;

int SketchSolver::addPoint(double x, double y) {
    int id = m_impl->nextEntityId++;
    EntityData data;
    data.type = EntityType::Point;
    data.x = x;
    data.y = y;
    m_impl->entities[id] = data;
    m_impl->dof += 2; // Each free point adds 2 DOF
    return id;
}

int SketchSolver::addLine(int startPointId, int endPointId) {
    int id = m_impl->nextEntityId++;
    EntityData data;
    data.type = EntityType::Line;
    data.ref1 = startPointId;
    data.ref2 = endPointId;
    m_impl->entities[id] = data;
    return id;
}

int SketchSolver::addCircle(int centerPointId, double radius) {
    int id = m_impl->nextEntityId++;
    EntityData data;
    data.type = EntityType::Circle;
    data.ref1 = centerPointId;
    data.radius = radius;
    m_impl->entities[id] = data;
    m_impl->dof += 1; // Radius adds 1 DOF
    return id;
}

int SketchSolver::addArc(int centerPointId, int startPointId, int endPointId) {
    int id = m_impl->nextEntityId++;
    EntityData data;
    data.type = EntityType::Arc;
    data.ref1 = centerPointId;
    data.ref2 = startPointId;
    data.ref3 = endPointId;
    m_impl->entities[id] = data;
    return id;
}

int SketchSolver::addConstraint(ConstraintType type, int entity1, int entity2, double value) {
    int id = m_impl->nextConstraintId++;
    ConstraintData data;
    data.type = type;
    data.entity1 = entity1;
    data.entity2 = entity2;
    data.value = value;
    m_impl->constraints[id] = data;

    // Reduce DOF based on constraint type
    switch (type) {
        case ConstraintType::Fixed:
            m_impl->dof -= 2;
            break;
        case ConstraintType::Horizontal:
        case ConstraintType::Vertical:
        case ConstraintType::Distance:
        case ConstraintType::Angle:
        case ConstraintType::Radius:
        case ConstraintType::Diameter:
            m_impl->dof -= 1;
            break;
        case ConstraintType::Coincident:
            m_impl->dof -= 2;
            break;
        case ConstraintType::Parallel:
        case ConstraintType::Perpendicular:
        case ConstraintType::Equal:
        case ConstraintType::Tangent:
        case ConstraintType::PointOnLine:
        case ConstraintType::PointOnCircle:
            m_impl->dof -= 1;
            break;
    }

    if (m_impl->dof < 0) m_impl->dof = 0;

    return id;
}

void SketchSolver::removeConstraint(int constraintId) {
    m_impl->constraints.erase(constraintId);
}

void SketchSolver::removeEntity(int entityId) {
    auto it = m_impl->entities.find(entityId);
    if (it != m_impl->entities.end()) {
        if (it->second.type == EntityType::Point) {
            m_impl->dof -= 2;
        }
        m_impl->entities.erase(it);
    }

    // Remove constraints referencing this entity
    for (auto cit = m_impl->constraints.begin(); cit != m_impl->constraints.end();) {
        if (cit->second.entity1 == entityId || cit->second.entity2 == entityId) {
            cit = m_impl->constraints.erase(cit);
        } else {
            ++cit;
        }
    }
}

ConstraintResult SketchSolver::solve() {
    ConstraintResult result;

#ifdef TUBECAD_HAS_SOLVESPACE
    // TODO: Implement SolveSpace solving
    result.solved = false;
    result.message = "SolveSpace integration not yet implemented";
    result.status = ConstraintResult::Status::SolverError;
#else
    // Stub solver: just report current state
    result.dof = m_impl->dof;

    if (m_impl->dof == 0) {
        result.solved = true;
        result.status = ConstraintResult::Status::OK;
        result.message = "System is fully constrained (stub solver)";
    } else if (m_impl->dof > 0) {
        result.solved = true;
        result.status = ConstraintResult::Status::Underconstrained;
        result.message = "System is underconstrained with " + std::to_string(m_impl->dof) + " DOF";
    } else {
        result.solved = false;
        result.status = ConstraintResult::Status::Overconstrained;
        result.message = "System is overconstrained";
    }
#endif

    return result;
}

Geometry::Point3 SketchSolver::getPoint(int pointId) const {
    auto it = m_impl->entities.find(pointId);
    if (it != m_impl->entities.end() && it->second.type == EntityType::Point) {
        return Geometry::Point3(it->second.x, it->second.y, 0);
    }
    return Geometry::Point3::origin();
}

double SketchSolver::getRadius(int circleId) const {
    auto it = m_impl->entities.find(circleId);
    if (it != m_impl->entities.end() &&
        (it->second.type == EntityType::Circle || it->second.type == EntityType::Arc)) {
        return it->second.radius;
    }
    return 0.0;
}

int SketchSolver::degreesOfFreedom() const {
    return m_impl->dof;
}

bool SketchSolver::hasSolveSpaceBackend() const {
#ifdef TUBECAD_HAS_SOLVESPACE
    return true;
#else
    return false;
#endif
}

void SketchSolver::clear() {
    m_impl->entities.clear();
    m_impl->constraints.clear();
    m_impl->nextEntityId = 1;
    m_impl->nextConstraintId = 1;
    m_impl->dof = 0;
}

int SketchSolver::entityCount() const {
    return static_cast<int>(m_impl->entities.size());
}

int SketchSolver::constraintCount() const {
    return static_cast<int>(m_impl->constraints.size());
}

} // namespace TubeCAD::Solver
