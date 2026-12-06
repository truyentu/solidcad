// libs/TubeCAD.Solver/src/Sketch/SketchSolverImpl.h
// Private internal structures & deterministic Slvs system builder for SketchSolver (Layer 2, 0% VTK/QtGui).
#pragma once

#include <TubeCAD/Solver/Sketch/SketchSolver.h>

#include <cstdint>
#include <unordered_map>
#include <vector>

#ifdef TUBECAD_HAS_SOLVESPACE
#include <slvs.h>
#endif

namespace TubeCAD::Solver {

struct EntityData {
    EntityType type = EntityType::Point;
    double x = 0.0, y = 0.0;
    double radius = 0.0;
    int ref1 = -1, ref2 = -1, ref3 = -1;
};

struct ConstraintData {
    ConstraintType type = ConstraintType::Coincident;
    int entity1 = -1;
    int entity2 = -1;
    int entity3 = -1;
    double value = 0.0;
    int flags = 0;
    bool hasRawSlvsType = false;
    int rawSlvsType = 0;
};

#ifdef TUBECAD_HAS_SOLVESPACE
struct MappedSlvsEntity {
    Slvs_Entity ent = {};
    Slvs_hParam uParam = 0;
    Slvs_hParam vParam = 0;
    Slvs_hParam rParam = 0;
};

struct BuiltSlvsSystem {
    std::vector<Slvs_Param> params;
    std::vector<Slvs_Entity> entities;
    std::vector<Slvs_Constraint> constraints;
    std::vector<Slvs_hParam> draggedParams;
    std::unordered_map<int, MappedSlvsEntity> mappedEntities;
    // 1st hop of 2-hop reverse map: Slvs_hConstraint -> solverConstraintId
    std::unordered_map<Slvs_hConstraint, int> handleToSolverConstraintId;
};
#endif

class SketchSolver::Impl {
public:
    std::unordered_map<int, EntityData> entities;
    std::unordered_map<int, ConstraintData> constraints;
    std::vector<int> pendingDraggedEntityIds;
    int nextEntityId = 1;
    int nextConstraintId = 1;
    int dof = 0;

    static constexpr std::uint32_t WORKPLANE_GROUP_ID = 1;
    static constexpr std::uint32_t GROUP_ID = 2;

    void recomputeHeuristicDof();
    bool arePointsJoined(int ptA, int ptB) const;
    bool areLinesConstrainedParallel(int lineA, int lineB, int excludeConstraintId = -1) const;
    bool hasNonFiniteState() const;
#ifdef TUBECAD_HAS_SOLVESPACE
    struct SlvsBuilderCursor {
        BuiltSlvsSystem& out;
        const SketchSolver::Impl& impl;
        Slvs_Entity workplane = {};
        Slvs_Entity uAxisSeg = {};
        Slvs_Entity vAxisSeg = {};
        Slvs_hParam nextParamH = 1;
        Slvs_hEntity nextEntityH = 1;
        Slvs_hConstraint nextConstraintH = 1;
        int activeSolverCid = -1;

        Slvs_hParam pushParam(Slvs_hGroup grp, double val);
        void pushConstraint(int ctype, Slvs_hEntity wrkpl, double valA,
                            Slvs_hEntity ptA, Slvs_hEntity ptB,
                            Slvs_hEntity entA, Slvs_hEntity entB,
                            int other = 0, int other2 = 0);
        double geomRadiusOf(const EntityData& d) const;
    };

    static void emitExtendedDistanceConstraint(SlvsBuilderCursor& cur, const ConstraintData& cdata);
    BuiltSlvsSystem buildDeterministicSlvsSystem(int excludedSolverConstraintId = -1) const;
#endif
};

} // namespace TubeCAD::Solver
