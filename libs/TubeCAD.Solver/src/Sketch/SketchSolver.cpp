// libs/TubeCAD.Solver/src/Sketch/SketchSolver.cpp
// Thread-safe SketchSolver with Two-Stage Conflict Diagnostics & FatalError recovery (G-05, G-08).
#include "SketchSolverImpl.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <set>
#include <vector>

namespace TubeCAD::Solver {

namespace {
std::mutex& slvsProcessMutex()
{
    static std::mutex s_mutex;
    return s_mutex;
}
} // namespace

SketchSolver::SketchSolver() : m_impl(std::make_unique<Impl>()) {}
SketchSolver::~SketchSolver() = default;
SketchSolver::SketchSolver(SketchSolver&&) noexcept = default;
SketchSolver& SketchSolver::operator=(SketchSolver&&) noexcept = default;

int SketchSolver::addPoint(double x, double y)
{
    const int id = m_impl->nextEntityId++;
    m_impl->entities[id] = {EntityType::Point, x, y, 0.0, -1, -1, -1};
    m_impl->pendingDraggedEntityIds.clear();
    m_impl->recomputeHeuristicDof();
    return id;
}

int SketchSolver::addLine(int startPointId, int endPointId)
{
    const int id = m_impl->nextEntityId++;
    m_impl->entities[id] = {EntityType::Line, 0.0, 0.0, 0.0, startPointId, endPointId, -1};
    m_impl->pendingDraggedEntityIds.clear();
    return id;
}

int SketchSolver::addCircle(int centerPointId, double radius)
{
    const int id = m_impl->nextEntityId++;
    m_impl->entities[id] = {EntityType::Circle, 0.0, 0.0, radius, centerPointId, -1, -1};
    m_impl->pendingDraggedEntityIds.clear();
    m_impl->recomputeHeuristicDof();
    return id;
}

int SketchSolver::addArc(int centerPointId, int startPointId, int endPointId)
{
    const int id = m_impl->nextEntityId++;
    double r = 0.0;
    auto itC = m_impl->entities.find(centerPointId), itS = m_impl->entities.find(startPointId);
    if (itC != m_impl->entities.end() && itS != m_impl->entities.end()) {
        r = std::hypot(itS->second.x - itC->second.x, itS->second.y - itC->second.y);
    }
    m_impl->entities[id] = {EntityType::Arc, 0.0, 0.0, r, centerPointId, startPointId, endPointId};
    m_impl->pendingDraggedEntityIds.clear();
    m_impl->recomputeHeuristicDof();
    return id;
}

int SketchSolver::addConstraint(ConstraintType type, int entity1, int entity2, double value)
{
    return addConstraint3(type, entity1, entity2, -1, value, 0);
}

int SketchSolver::addConstraint3(ConstraintType type, int entity1, int entity2, int entity3, double value, int flags)
{
    const int id = m_impl->nextConstraintId++;
    m_impl->constraints[id] = {type, entity1, entity2, entity3, value, flags, false, 0};
    m_impl->pendingDraggedEntityIds.clear();
    m_impl->recomputeHeuristicDof();
    return id;
}

int SketchSolver::addRawSlvsConstraintForTest(int rawSlvsType, int entity1, int entity2, double value)
{
    const int id = m_impl->nextConstraintId++;
    m_impl->constraints[id] = {ConstraintType::Coincident, entity1, entity2, -1, value, 0, true, rawSlvsType};
    m_impl->pendingDraggedEntityIds.clear();
    m_impl->recomputeHeuristicDof();
    return id;
}

void SketchSolver::removeConstraint(int constraintId)
{
    m_impl->constraints.erase(constraintId);
    m_impl->pendingDraggedEntityIds.clear();
    m_impl->recomputeHeuristicDof();
}

void SketchSolver::removeEntity(int entityId)
{
    m_impl->entities.erase(entityId);
    m_impl->pendingDraggedEntityIds.clear();
    for (auto cit = m_impl->constraints.begin(); cit != m_impl->constraints.end();) {
        if (cit->second.entity1 == entityId || cit->second.entity2 == entityId || cit->second.entity3 == entityId) {
            cit = m_impl->constraints.erase(cit);
        } else {
            ++cit;
        }
    }
    m_impl->recomputeHeuristicDof();
}

ConstraintResult SketchSolver::solve()
{
    ConstraintResult result;
    if (m_impl->hasNonFiniteState()) {
        m_impl->pendingDraggedEntityIds.clear();
        result.solved = false;
        result.status = ConstraintResult::Status::SolverError;
        result.message = "Non-finite NaN/Inf entity or constraint value";
        return result;
    }

#ifdef TUBECAD_HAS_SOLVESPACE
    const bool hasArc = std::any_of(m_impl->entities.begin(), m_impl->entities.end(),
                                    [](const auto& kv) { return kv.second.type == EntityType::Arc; });
    if (m_impl->constraints.empty() && !hasArc) {
        m_impl->pendingDraggedEntityIds.clear();
        m_impl->recomputeHeuristicDof();
        result.dof = m_impl->dof;
        result.solved = true;
        result.status = (result.dof == 0) ? ConstraintResult::Status::OK : ConstraintResult::Status::Underconstrained;
        result.message = (result.dof == 0) ? "Fully constrained" : ("Underconstrained: " + std::to_string(result.dof) + " DOF");
        return result;
    }

    BuiltSlvsSystem built = m_impl->buildDeterministicSlvsSystem();
    m_impl->pendingDraggedEntityIds.clear();
    const std::vector<Slvs_Param> initialParams = built.params;

    Slvs_System sys = {};
    sys.param = built.params.empty() ? nullptr : built.params.data();
    sys.params = static_cast<int>(built.params.size());
    sys.entity = built.entities.empty() ? nullptr : built.entities.data();
    sys.entities = static_cast<int>(built.entities.size());
    sys.constraint = built.constraints.empty() ? nullptr : built.constraints.data();
    sys.constraints = static_cast<int>(built.constraints.size());
    sys.dragged = built.draggedParams.empty() ? nullptr : built.draggedParams.data();
    sys.ndragged = static_cast<int>(built.draggedParams.size());
    sys.calculateFaileds = 0; // Stage 1 Fast 60 FPS path
    sys.failed = nullptr;
    sys.faileds = 0;

    std::string fatalErrStr;
    {
        std::lock_guard<std::mutex> lock(slvsProcessMutex());
        Slvs_Solve(&sys, Impl::GROUP_ID);
        if (sys.result == SLVS_RESULT_FATAL_ERROR) {
            const char* rawMsg = Slvs_GetLastFatalError();
            fatalErrStr = (rawMsg && rawMsg[0] != '\0') ? std::string(rawMsg) : std::string("Internal libslvs fatal error");
        } else if (sys.result == SLVS_RESULT_INCONSISTENT || sys.result == SLVS_RESULT_DIDNT_CONVERGE) {
            // Stage 2 Conflict Diagnosis: allocate failedBuf, enable calculateFaileds = 1, and map 1st hop
            result.usedSecondStageDiagnosis = true;
            std::set<int> conflictSet;

            if (!built.constraints.empty()) {
                std::vector<Slvs_Param> diagParams = initialParams;
                std::vector<Slvs_hConstraint> failedBuf(built.constraints.size(), 0);
                Slvs_System diagSys = {};
                diagSys.param = diagParams.empty() ? nullptr : diagParams.data();
                diagSys.params = static_cast<int>(diagParams.size());
                diagSys.entity = built.entities.empty() ? nullptr : built.entities.data();
                diagSys.entities = static_cast<int>(built.entities.size());
                diagSys.constraint = built.constraints.data();
                diagSys.constraints = static_cast<int>(built.constraints.size());
                diagSys.calculateFaileds = 1;
                diagSys.failed = failedBuf.data();
                diagSys.faileds = static_cast<int>(failedBuf.size());

                Slvs_Solve(&diagSys, Impl::GROUP_ID);
                const int reported = std::clamp(diagSys.faileds, 0, static_cast<int>(failedBuf.size()));
                for (int i = 0; i < reported; ++i) {
                    auto it = built.handleToSolverConstraintId.find(failedBuf[static_cast<std::size_t>(i)]);
                    if (it != built.handleToSolverConstraintId.end()) {
                        conflictSet.insert(it->second);
                    }
                }
            }

            // Leave-one-out minimal repairable check (time-bounded <= 120 ms, up to 256 constraints,
            // probing newest constraints first to catch substitution-eliminated & multi-handle conflicts)
            if (m_impl->constraints.size() <= 256) {
                std::vector<int> sortedCids;
                sortedCids.reserve(m_impl->constraints.size());
                for (const auto& [cid, _] : m_impl->constraints) sortedCids.push_back(cid);
                std::sort(sortedCids.rbegin(), sortedCids.rend());

                std::set<int> fixedEntityIds;
                for (const auto& [cid, cd] : m_impl->constraints) {
                    if (!cd.hasRawSlvsType && cd.type == ConstraintType::Fixed) fixedEntityIds.insert(cd.entity1);
                }

                const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(120);
                std::set<int> repairableIds;
                for (int candidateCid : sortedCids) {
                    if (std::chrono::steady_clock::now() > deadline) break;
                    BuiltSlvsSystem reduced = m_impl->buildDeterministicSlvsSystem(candidateCid);
                    Slvs_System probeSys = {};
                    probeSys.param = reduced.params.empty() ? nullptr : reduced.params.data();
                    probeSys.params = static_cast<int>(reduced.params.size());
                    probeSys.entity = reduced.entities.empty() ? nullptr : reduced.entities.data();
                    probeSys.entities = static_cast<int>(reduced.entities.size());
                    probeSys.constraint = reduced.constraints.empty() ? nullptr : reduced.constraints.data();
                    probeSys.constraints = static_cast<int>(reduced.constraints.size());
                    probeSys.calculateFaileds = 0;
                    Slvs_Solve(&probeSys, Impl::GROUP_ID);
                    if (probeSys.result == SLVS_RESULT_DIDNT_CONVERGE || probeSys.result == SLVS_RESULT_INCONSISTENT) {
                        // Break collinear/coincident Jacobian singularity (e.g. y2==y1 after prior Horizontal solve)
                        BuiltSlvsSystem perturbed = m_impl->buildDeterministicSlvsSystem(candidateCid);
                        int salt = 1;
                        for (const auto& [eid, me] : perturbed.mappedEntities) {
                            if (fixedEntityIds.count(eid) != 0 && candidateCid >= 0) {
                                auto itEx = m_impl->constraints.find(candidateCid);
                                if (itEx == m_impl->constraints.end() ||
                                    itEx->second.type != ConstraintType::Fixed || itEx->second.entity1 != eid) {
                                    continue;
                                }
                            }
                            if (me.uParam >= 1 && me.uParam <= perturbed.params.size())
                                perturbed.params[me.uParam - 1].val += 0.137 * ((salt++ % 7) + 1);
                            if (me.vParam >= 1 && me.vParam <= perturbed.params.size())
                                perturbed.params[me.vParam - 1].val += 0.271 * ((salt++ % 7) + 1);
                        }
                        probeSys.param = perturbed.params.empty() ? nullptr : perturbed.params.data();
                        probeSys.params = static_cast<int>(perturbed.params.size());
                        probeSys.entity = perturbed.entities.empty() ? nullptr : perturbed.entities.data();
                        probeSys.entities = static_cast<int>(perturbed.entities.size());
                        probeSys.constraint = perturbed.constraints.empty() ? nullptr : perturbed.constraints.data();
                        probeSys.constraints = static_cast<int>(perturbed.constraints.size());
                        Slvs_Solve(&probeSys, Impl::GROUP_ID);
                    }
                    if (probeSys.result == SLVS_RESULT_OKAY || probeSys.result == SLVS_RESULT_REDUNDANT_OKAY) {
                        repairableIds.insert(candidateCid);
                    }
                }
                if (!repairableIds.empty()) {
                    conflictSet.insert(repairableIds.begin(), repairableIds.end());
                }
            }

            result.conflictingConstraintIds.assign(conflictSet.begin(), conflictSet.end());
        }
    }

    result.dof = sys.dof;
    m_impl->dof = sys.dof;
    switch (sys.result) {
        case SLVS_RESULT_OKAY:
        case SLVS_RESULT_REDUNDANT_OKAY:
            result.solved = true;
            result.status = (sys.dof == 0) ? ConstraintResult::Status::OK : ConstraintResult::Status::Underconstrained;
            result.message = (sys.dof == 0) ? "Fully constrained" : ("Underconstrained: " + std::to_string(sys.dof) + " DOF");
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
        case SLVS_RESULT_FATAL_ERROR:
            result.solved = false;
            result.status = ConstraintResult::Status::SolverError;
            result.message = fatalErrStr;
            break;
        default:
            result.solved = false;
            result.status = ConstraintResult::Status::SolverError;
            result.message = (sys.result == SLVS_RESULT_TOO_MANY_UNKNOWNS) ? "Too many unknowns" : "Unknown solver error";
            break;
    }

    if (result.solved) {
        auto readParam = [&](Slvs_hParam ph) -> double {
            return (ph >= 1 && ph <= built.params.size()) ? built.params[ph - 1].val : 0.0;
        };
        for (auto& [id, data] : m_impl->entities) {
            auto itM = built.mappedEntities.find(id);
            if (itM == built.mappedEntities.end()) continue;
            if (data.type == EntityType::Point) {
                if (itM->second.uParam) data.x = readParam(itM->second.uParam);
                if (itM->second.vParam) data.y = readParam(itM->second.vParam);
            } else if (data.type == EntityType::Circle && itM->second.rParam) {
                const double r = readParam(itM->second.rParam);
                if (std::isfinite(r) && r > 0.0) data.radius = r;
            }
        }
        for (auto& [id, data] : m_impl->entities) {
            if (data.type == EntityType::Arc) {
                auto itC = m_impl->entities.find(data.ref1), itS = m_impl->entities.find(data.ref2);
                if (itC != m_impl->entities.end() && itS != m_impl->entities.end()) {
                    const double r = std::hypot(itS->second.x - itC->second.x, itS->second.y - itC->second.y);
                    if (std::isfinite(r) && r > 0.0) data.radius = r;
                }
            }
        }
    }
#else
    result.dof = m_impl->dof;
    result.solved = (m_impl->dof >= 0);
    result.status = (m_impl->dof == 0) ? ConstraintResult::Status::OK
                  : (m_impl->dof > 0 ? ConstraintResult::Status::Underconstrained : ConstraintResult::Status::Overconstrained);
    result.message = (m_impl->dof == 0) ? "System is fully constrained (stub solver)"
                   : ("System DOF: " + std::to_string(m_impl->dof));
#endif
    return result;
}

Geometry::Point3 SketchSolver::getPoint(int pointId) const
{
    auto it = m_impl->entities.find(pointId);
    return (it != m_impl->entities.end() && it->second.type == EntityType::Point)
        ? Geometry::Point3(it->second.x, it->second.y, 0.0)
        : Geometry::Point3::origin();
}

void SketchSolver::setPoint(int pointId, double x, double y)
{
    auto it = m_impl->entities.find(pointId);
    if (it != m_impl->entities.end() && it->second.type == EntityType::Point) {
        if (it->second.x != x || it->second.y != y) {
            if (std::find(m_impl->pendingDraggedEntityIds.begin(), m_impl->pendingDraggedEntityIds.end(), pointId) ==
                m_impl->pendingDraggedEntityIds.end()) {
                m_impl->pendingDraggedEntityIds.push_back(pointId);
            }
        }
        it->second.x = x;
        it->second.y = y;
    }
}

double SketchSolver::getRadius(int circleId) const
{
    auto it = m_impl->entities.find(circleId);
    return (it != m_impl->entities.end() && (it->second.type == EntityType::Circle || it->second.type == EntityType::Arc))
        ? it->second.radius
        : 0.0;
}

void SketchSolver::setRadius(int circleId, double radius)
{
    auto it = m_impl->entities.find(circleId);
    if (it != m_impl->entities.end() && (it->second.type == EntityType::Circle || it->second.type == EntityType::Arc) &&
        std::isfinite(radius) && radius > 0.0) {
        if (it->second.radius != radius) {
            if (std::find(m_impl->pendingDraggedEntityIds.begin(), m_impl->pendingDraggedEntityIds.end(), circleId) ==
                m_impl->pendingDraggedEntityIds.end()) {
                m_impl->pendingDraggedEntityIds.push_back(circleId);
            }
        }
        it->second.radius = radius;
    }
}

int SketchSolver::degreesOfFreedom() const { return m_impl->dof; }
bool SketchSolver::hasSolveSpaceBackend() const
{
#ifdef TUBECAD_HAS_SOLVESPACE
    return true;
#else
    return false;
#endif
}

void SketchSolver::clear()
{
    m_impl->entities.clear();
    m_impl->constraints.clear();
    m_impl->pendingDraggedEntityIds.clear();
    m_impl->nextEntityId = m_impl->nextConstraintId = 1;
    m_impl->dof = 0;
}

int SketchSolver::entityCount() const { return static_cast<int>(m_impl->entities.size()); }
int SketchSolver::constraintCount() const { return static_cast<int>(m_impl->constraints.size()); }

} // namespace TubeCAD::Solver
