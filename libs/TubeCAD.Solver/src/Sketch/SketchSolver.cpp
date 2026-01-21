// libs/TubeCAD.Solver/src/Sketch/SketchSolver.cpp
#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <unordered_map>
#include <cmath>
#include <vector>

#ifdef TUBECAD_HAS_SOLVESPACE
#include <slvs.h>
#endif

namespace TubeCAD::Solver {

// ============================================================================
// Data structures
// ============================================================================

struct EntityData {
    EntityType type;
    double x = 0, y = 0;      // For points
    double radius = 0;        // For circles/arcs
    int ref1 = -1, ref2 = -1, ref3 = -1; // References to other entities

#ifdef TUBECAD_HAS_SOLVESPACE
    Slvs_Entity slvsEntity = {};  // SolveSpace entity handle
#endif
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
    static constexpr uint32_t GROUP_ID = 1;
    Slvs_Entity workplane = {};
    bool workplaneCreated = false;

    void ensureWorkplane() {
        if (!workplaneCreated) {
            workplane = Slvs_AddBase2D(GROUP_ID);
            workplaneCreated = true;
        }
    }

    void clearSlvsState() {
        Slvs_ClearSketch();
        workplaneCreated = false;
        workplane = {};
    }
#endif

    Impl() = default;
    ~Impl() = default;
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
    // Clear previous SolveSpace state
    m_impl->clearSlvsState();
    m_impl->ensureWorkplane();

    // Build entities in SolveSpace
    // First pass: create all points
    for (auto& [id, data] : m_impl->entities) {
        if (data.type == EntityType::Point) {
            data.slvsEntity = Slvs_AddPoint2D(Impl::GROUP_ID, data.x, data.y, m_impl->workplane);
        }
    }

    // Second pass: create lines and circles that reference points
    for (auto& [id, data] : m_impl->entities) {
        if (data.type == EntityType::Line) {
            auto it1 = m_impl->entities.find(data.ref1);
            auto it2 = m_impl->entities.find(data.ref2);
            if (it1 != m_impl->entities.end() && it2 != m_impl->entities.end()) {
                data.slvsEntity = Slvs_AddLine2D(Impl::GROUP_ID,
                                                  it1->second.slvsEntity,
                                                  it2->second.slvsEntity,
                                                  m_impl->workplane);
            }
        } else if (data.type == EntityType::Circle) {
            auto itCenter = m_impl->entities.find(data.ref1);
            if (itCenter != m_impl->entities.end()) {
                Slvs_Entity normal = Slvs_AddNormal2D(Impl::GROUP_ID, m_impl->workplane);
                Slvs_Entity radiusE = Slvs_AddDistance(Impl::GROUP_ID, data.radius, m_impl->workplane);
                data.slvsEntity = Slvs_AddCircle(Impl::GROUP_ID, normal,
                                                  itCenter->second.slvsEntity,
                                                  radiusE, m_impl->workplane);
            }
        }
    }

    // Add constraints
    for (const auto& [id, cdata] : m_impl->constraints) {
        auto it1 = m_impl->entities.find(cdata.entity1);
        auto it2 = m_impl->entities.find(cdata.entity2);

        Slvs_Entity e1 = (it1 != m_impl->entities.end()) ? it1->second.slvsEntity : Slvs_Entity{};
        Slvs_Entity e2 = (it2 != m_impl->entities.end()) ? it2->second.slvsEntity : Slvs_Entity{};

        switch (cdata.type) {
            case ConstraintType::Coincident:
                if (e1.h && e2.h) {
                    Slvs_Coincident(Impl::GROUP_ID, e1, e2, m_impl->workplane);
                }
                break;

            case ConstraintType::Horizontal:
                if (e1.h) {
                    Slvs_Horizontal(Impl::GROUP_ID, e1, m_impl->workplane, Slvs_Entity{});
                }
                break;

            case ConstraintType::Vertical:
                if (e1.h) {
                    Slvs_Vertical(Impl::GROUP_ID, e1, m_impl->workplane, Slvs_Entity{});
                }
                break;

            case ConstraintType::Distance:
                if (e1.h && e2.h) {
                    Slvs_Distance(Impl::GROUP_ID, e1, e2, cdata.value, m_impl->workplane);
                }
                break;

            case ConstraintType::Parallel:
                if (e1.h && e2.h) {
                    Slvs_Parallel(Impl::GROUP_ID, e1, e2, m_impl->workplane);
                }
                break;

            case ConstraintType::Perpendicular:
                if (e1.h && e2.h) {
                    Slvs_Perpendicular(Impl::GROUP_ID, e1, e2, m_impl->workplane, 0);
                }
                break;

            case ConstraintType::Equal:
                if (e1.h && e2.h) {
                    Slvs_Equal(Impl::GROUP_ID, e1, e2, m_impl->workplane);
                }
                break;

            case ConstraintType::Fixed:
                if (e1.h) {
                    Slvs_Dragged(Impl::GROUP_ID, e1, m_impl->workplane);
                }
                break;

            case ConstraintType::Diameter:
                if (e1.h) {
                    Slvs_Diameter(Impl::GROUP_ID, e1, cdata.value);
                }
                break;

            default:
                // Other constraint types not yet implemented
                break;
        }
    }

    // Solve
    Slvs_hConstraint* failedConstraints = nullptr;
    Slvs_SolveResult solveResult = Slvs_SolveSketch(Impl::GROUP_ID, &failedConstraints);

    result.dof = solveResult.dof;

    switch (solveResult.result) {
        case SLVS_RESULT_OKAY:
        case SLVS_RESULT_REDUNDANT_OKAY:
            result.solved = true;
            if (solveResult.dof == 0) {
                result.status = ConstraintResult::Status::OK;
                result.message = "Fully constrained";
            } else {
                result.status = ConstraintResult::Status::Underconstrained;
                result.message = "Underconstrained: " + std::to_string(solveResult.dof) + " DOF";
            }
            break;

        case SLVS_RESULT_INCONSISTENT:
            result.solved = false;
            result.status = ConstraintResult::Status::Overconstrained;
            result.message = "Inconsistent constraints";
            break;

        case SLVS_RESULT_DIDNT_CONVERGE:
            result.solved = false;
            result.status = ConstraintResult::Status::SolverError;
            result.message = "Solver did not converge";
            break;

        case SLVS_RESULT_TOO_MANY_UNKNOWNS:
            result.solved = false;
            result.status = ConstraintResult::Status::SolverError;
            result.message = "Too many unknowns";
            break;

        default:
            result.solved = false;
            result.status = ConstraintResult::Status::SolverError;
            result.message = "Unknown solver error";
            break;
    }

    // Update entity positions from solved params
    if (result.solved) {
        for (auto& [id, data] : m_impl->entities) {
            if (data.type == EntityType::Point && data.slvsEntity.h != 0) {
                // Get solved param values for this point
                // Point2D uses param[0] for u and param[1] for v
                if (data.slvsEntity.param[0] != 0) {
                    data.x = Slvs_GetParamValue(data.slvsEntity.param[0]);
                }
                if (data.slvsEntity.param[1] != 0) {
                    data.y = Slvs_GetParamValue(data.slvsEntity.param[1]);
                }
            }
        }
    }

    // Free failed constraints array if allocated
    if (failedConstraints) {
        free(failedConstraints);
    }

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

#ifdef TUBECAD_HAS_SOLVESPACE
    m_impl->clearSlvsState();
#endif
}

int SketchSolver::entityCount() const {
    return static_cast<int>(m_impl->entities.size());
}

int SketchSolver::constraintCount() const {
    return static_cast<int>(m_impl->constraints.size());
}

} // namespace TubeCAD::Solver
