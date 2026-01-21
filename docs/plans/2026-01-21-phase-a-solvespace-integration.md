# Phase A: SolveSpace Integration - Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Integrate SolveSpace libslvs vào TubeCAD.Solver để SketchSolver có thể solve constraints thực sự.

**Architecture:** Clone SolveSpace vào thirdparty/, build libslvs, update SketchSolver.cpp để sử dụng Slvs_System khi TUBECAD_HAS_SOLVESPACE được define.

**Tech Stack:** SolveSpace libslvs, CMake, C++17

**Design Doc:** `docs/plans/2026-01-21-hybrid-cad-design.md`

---

## Task A1: Clone và Setup SolveSpace

**Files:**
- Create: `libs/TubeCAD.Solver/thirdparty/solvespace/` (git clone)
- Modify: `libs/TubeCAD.Solver/CMakeLists.txt`

**Step 1: Clone SolveSpace repository**

```bash
cd libs/TubeCAD.Solver
mkdir -p thirdparty
cd thirdparty
git clone --depth 1 https://github.com/solvespace/solvespace.git
```

**Step 2: Verify slvs.h exists**

```bash
ls libs/TubeCAD.Solver/thirdparty/solvespace/include/slvs.h
```

Expected: File exists

**Step 3: Verify CMake can find SolveSpace**

```bash
cd E:/DEV_CONTEXT_PROJECTs/stl_CAD
cmake -B build -DTUBECAD_BUILD_NEW_LIBS=ON -DTUBECAD_USE_SOLVESPACE=ON 2>&1 | grep -i solvespace
```

Expected: No "SolveSpace not found" warning

**Step 4: Commit**

```bash
cd E:/DEV_CONTEXT_PROJECTs/stl_CAD
echo "thirdparty/solvespace/" >> libs/TubeCAD.Solver/.gitignore
git add libs/TubeCAD.Solver/.gitignore
git commit -m "chore(solver): add SolveSpace as thirdparty dependency

Clone via: git clone --depth 1 https://github.com/solvespace/solvespace.git

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task A2: Implement SolveSpace Backend trong SketchSolver

**Files:**
- Modify: `libs/TubeCAD.Solver/src/Sketch/SketchSolver.cpp`

**Step 1: Update Impl class với SolveSpace structures**

Trong `SketchSolver.cpp`, update class `Impl`:

```cpp
#ifdef TUBECAD_HAS_SOLVESPACE
#include <slvs.h>
#endif

class SketchSolver::Impl {
public:
    std::unordered_map<int, EntityData> entities;
    std::unordered_map<int, ConstraintData> constraints;
    int nextEntityId = 1;
    int nextConstraintId = 1;
    int dof = 0;

#ifdef TUBECAD_HAS_SOLVESPACE
    // SolveSpace system
    static constexpr int MAX_PARAMS = 10000;
    static constexpr int MAX_ENTITIES = 5000;
    static constexpr int MAX_CONSTRAINTS = 5000;

    Slvs_Param params[MAX_PARAMS];
    Slvs_Entity slvsEntities[MAX_ENTITIES];
    Slvs_Constraint slvsConstraints[MAX_CONSTRAINTS];
    int paramCount = 0;
    int entityCount = 0;
    int constraintCount = 0;

    Slvs_hGroup groupId = 1;
    Slvs_hEntity workplaneId = 0;

    // Mapping from our IDs to SolveSpace handles
    std::unordered_map<int, Slvs_hEntity> entityHandles;
    std::unordered_map<int, Slvs_hParam> paramHandles;  // point -> first param handle
#endif

    Impl() {
#ifdef TUBECAD_HAS_SOLVESPACE
        setupWorkplane();
#endif
    }

#ifdef TUBECAD_HAS_SOLVESPACE
    void setupWorkplane() {
        // Create origin point at (0,0,0)
        Slvs_hParam px = addParam(0.0);
        Slvs_hParam py = addParam(0.0);
        Slvs_hParam pz = addParam(0.0);

        Slvs_hEntity origin = addSlvsEntity(SLVS_E_POINT_IN_3D, -1,
                                             px, py, pz, 0);

        // Create normal (quaternion for XY plane: identity rotation)
        Slvs_hParam qw = addParam(1.0);
        Slvs_hParam qx = addParam(0.0);
        Slvs_hParam qy = addParam(0.0);
        Slvs_hParam qz = addParam(0.0);

        Slvs_hEntity normal = addSlvsEntity(SLVS_E_NORMAL_IN_3D, -1,
                                             qw, qx, qy, qz);

        // Create workplane
        workplaneId = addSlvsEntity(SLVS_E_WORKPLANE, -1, 0, 0, 0, 0);
        slvsEntities[entityCount - 1].point[0] = origin;
        slvsEntities[entityCount - 1].normal = normal;
    }

    Slvs_hParam addParam(double val) {
        Slvs_hParam h = paramCount + 1;
        params[paramCount].h = h;
        params[paramCount].group = groupId;
        params[paramCount].val = val;
        paramCount++;
        return h;
    }

    Slvs_hEntity addSlvsEntity(int type, int wrkpl,
                                Slvs_hParam p0, Slvs_hParam p1,
                                Slvs_hParam p2, Slvs_hParam p3) {
        Slvs_hEntity h = entityCount + 1;
        slvsEntities[entityCount].h = h;
        slvsEntities[entityCount].group = groupId;
        slvsEntities[entityCount].type = type;
        slvsEntities[entityCount].wrkpl = wrkpl;
        slvsEntities[entityCount].param[0] = p0;
        slvsEntities[entityCount].param[1] = p1;
        slvsEntities[entityCount].param[2] = p2;
        slvsEntities[entityCount].param[3] = p3;
        entityCount++;
        return h;
    }
#endif
};
```

**Step 2: Update addPoint() để tạo SolveSpace entity**

```cpp
int SketchSolver::addPoint(double x, double y) {
    int id = m_impl->nextEntityId++;
    EntityData data;
    data.type = EntityType::Point;
    data.x = x;
    data.y = y;
    m_impl->entities[id] = data;
    m_impl->dof += 2;

#ifdef TUBECAD_HAS_SOLVESPACE
    Slvs_hParam px = m_impl->addParam(x);
    Slvs_hParam py = m_impl->addParam(y);
    Slvs_hEntity h = m_impl->addSlvsEntity(SLVS_E_POINT_IN_2D,
                                            m_impl->workplaneId,
                                            px, py, 0, 0);
    m_impl->entityHandles[id] = h;
    m_impl->paramHandles[id] = px;  // Store first param for retrieval
#endif

    return id;
}
```

**Step 3: Update addLine() để tạo SolveSpace line entity**

```cpp
int SketchSolver::addLine(int startPointId, int endPointId) {
    int id = m_impl->nextEntityId++;
    EntityData data;
    data.type = EntityType::Line;
    data.ref1 = startPointId;
    data.ref2 = endPointId;
    m_impl->entities[id] = data;

#ifdef TUBECAD_HAS_SOLVESPACE
    Slvs_hEntity startH = m_impl->entityHandles[startPointId];
    Slvs_hEntity endH = m_impl->entityHandles[endPointId];

    Slvs_hEntity h = m_impl->entityCount + 1;
    m_impl->slvsEntities[m_impl->entityCount].h = h;
    m_impl->slvsEntities[m_impl->entityCount].group = m_impl->groupId;
    m_impl->slvsEntities[m_impl->entityCount].type = SLVS_E_LINE_SEGMENT;
    m_impl->slvsEntities[m_impl->entityCount].wrkpl = m_impl->workplaneId;
    m_impl->slvsEntities[m_impl->entityCount].point[0] = startH;
    m_impl->slvsEntities[m_impl->entityCount].point[1] = endH;
    m_impl->entityCount++;

    m_impl->entityHandles[id] = h;
#endif

    return id;
}
```

**Step 4: Update addConstraint() để tạo SolveSpace constraint**

```cpp
int SketchSolver::addConstraint(ConstraintType type, int entity1, int entity2, double value) {
    int id = m_impl->nextConstraintId++;
    ConstraintData data;
    data.type = type;
    data.entity1 = entity1;
    data.entity2 = entity2;
    data.value = value;
    m_impl->constraints[id] = data;

    // Update DOF (existing code)
    switch (type) {
        case ConstraintType::Fixed: m_impl->dof -= 2; break;
        case ConstraintType::Horizontal:
        case ConstraintType::Vertical:
        case ConstraintType::Distance:
            m_impl->dof -= 1; break;
        case ConstraintType::Coincident: m_impl->dof -= 2; break;
        case ConstraintType::Perpendicular:
        case ConstraintType::Parallel:
            m_impl->dof -= 1; break;
        default: break;
    }
    if (m_impl->dof < 0) m_impl->dof = 0;

#ifdef TUBECAD_HAS_SOLVESPACE
    Slvs_Constraint c = {};
    c.h = m_impl->constraintCount + 1;
    c.group = m_impl->groupId;
    c.wrkpl = m_impl->workplaneId;
    c.valA = value;

    Slvs_hEntity h1 = m_impl->entityHandles.count(entity1) ?
                       m_impl->entityHandles[entity1] : 0;
    Slvs_hEntity h2 = m_impl->entityHandles.count(entity2) ?
                       m_impl->entityHandles[entity2] : 0;

    switch (type) {
        case ConstraintType::Coincident:
            c.type = SLVS_C_POINTS_COINCIDENT;
            c.ptA = h1;
            c.ptB = h2;
            break;
        case ConstraintType::Horizontal:
            c.type = SLVS_C_HORIZONTAL;
            c.entityA = h1;
            break;
        case ConstraintType::Vertical:
            c.type = SLVS_C_VERTICAL;
            c.entityA = h1;
            break;
        case ConstraintType::Distance:
            c.type = SLVS_C_PT_PT_DISTANCE;
            c.ptA = h1;
            c.ptB = h2;
            break;
        case ConstraintType::Perpendicular:
            c.type = SLVS_C_PERPENDICULAR;
            c.entityA = h1;
            c.entityB = h2;
            break;
        case ConstraintType::Parallel:
            c.type = SLVS_C_PARALLEL;
            c.entityA = h1;
            c.entityB = h2;
            break;
        default:
            return id;  // Skip unsupported constraint types
    }

    m_impl->slvsConstraints[m_impl->constraintCount] = c;
    m_impl->constraintCount++;
#endif

    return id;
}
```

**Step 5: Update solve() để gọi SolveSpace solver**

```cpp
ConstraintResult SketchSolver::solve() {
    ConstraintResult result;

#ifdef TUBECAD_HAS_SOLVESPACE
    Slvs_System sys = {};
    sys.param = m_impl->params;
    sys.params = m_impl->paramCount;
    sys.entity = m_impl->slvsEntities;
    sys.entities = m_impl->entityCount;
    sys.constraint = m_impl->slvsConstraints;
    sys.constraints = m_impl->constraintCount;

    sys.dragged[0] = 0;
    sys.dragged[1] = 0;
    sys.dragged[2] = 0;
    sys.dragged[3] = 0;

    Slvs_Solve(&sys, m_impl->groupId);

    result.dof = sys.dof;

    if (sys.result == SLVS_RESULT_OKAY) {
        result.solved = true;
        result.status = ConstraintResult::Status::OK;
        result.message = "Solved successfully";

        // Update our entity positions from solved params
        for (auto& [id, data] : m_impl->entities) {
            if (data.type == EntityType::Point) {
                Slvs_hParam px = m_impl->paramHandles[id];
                data.x = m_impl->params[px - 1].val;
                data.y = m_impl->params[px].val;  // px+1
            }
        }
    } else if (sys.result == SLVS_RESULT_INCONSISTENT) {
        result.solved = false;
        result.status = ConstraintResult::Status::Overconstrained;
        result.message = "Inconsistent constraints";
    } else if (sys.result == SLVS_RESULT_DIDNT_CONVERGE) {
        result.solved = false;
        result.status = ConstraintResult::Status::SolverError;
        result.message = "Solver did not converge";
    } else if (sys.result == SLVS_RESULT_TOO_MANY_UNKNOWNS) {
        result.solved = false;
        result.status = ConstraintResult::Status::SolverError;
        result.message = "Too many unknowns";
    }
#else
    // Stub solver (existing code)
    result.dof = m_impl->dof;
    if (m_impl->dof == 0) {
        result.solved = true;
        result.status = ConstraintResult::Status::OK;
        result.message = "Fully constrained (stub)";
    } else if (m_impl->dof > 0) {
        result.solved = true;
        result.status = ConstraintResult::Status::Underconstrained;
        result.message = "Underconstrained: " + std::to_string(m_impl->dof) + " DOF";
    } else {
        result.solved = false;
        result.status = ConstraintResult::Status::Overconstrained;
        result.message = "Overconstrained";
    }
#endif

    return result;
}
```

**Step 6: Build với SolveSpace enabled**

```bash
cd E:/DEV_CONTEXT_PROJECTs/stl_CAD
cmake -B build -DTUBECAD_BUILD_NEW_LIBS=ON -DTUBECAD_USE_SOLVESPACE=ON
cmake --build build --config Release --target TubeCAD.Solver
```

Expected: Build thành công

**Step 7: Commit**

```bash
git add libs/TubeCAD.Solver/src/Sketch/SketchSolver.cpp
git commit -m "feat(solver): integrate SolveSpace libslvs backend

- Add SolveSpace entities for points and lines
- Add constraint translation to SLVS types
- Call Slvs_Solve() and update point positions
- Fallback to stub when TUBECAD_HAS_SOLVESPACE not defined

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task A3: Test SolveSpace Integration

**Files:**
- Create: `libs/TubeCAD.Solver/tests/test_sketch_solver.cpp` (optional)

**Step 1: Viết simple integration test**

Tạo file test hoặc main test:

```cpp
// Test: 2 points, 1 line, horizontal constraint
#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <iostream>
#include <cassert>
#include <cmath>

void testHorizontalLine() {
    TubeCAD::Solver::SketchSolver solver;

    // Add 2 points: p1 at (0,0), p2 at (100, 50)
    int p1 = solver.addPoint(0, 0);
    int p2 = solver.addPoint(100, 50);

    // Add line between them
    int line = solver.addLine(p1, p2);

    // Fix p1 at origin
    solver.addConstraint(TubeCAD::Solver::ConstraintType::Fixed, p1);

    // Make line horizontal
    solver.addConstraint(TubeCAD::Solver::ConstraintType::Horizontal, line);

    // Solve
    auto result = solver.solve();

    std::cout << "Backend: " << (solver.hasSolveSpaceBackend() ? "SolveSpace" : "Stub") << "\n";
    std::cout << "Solved: " << result.solved << "\n";
    std::cout << "DOF: " << result.dof << "\n";
    std::cout << "Message: " << result.message << "\n";

    // Check p2 moved to same Y as p1
    auto pt2 = solver.getPoint(p2);
    std::cout << "P2 after solve: (" << pt2.x() << ", " << pt2.y() << ")\n";

    if (solver.hasSolveSpaceBackend()) {
        // P2.y should be 0 (same as P1.y) for horizontal line
        assert(std::abs(pt2.y()) < 0.001);
        std::cout << "TEST PASSED: Horizontal constraint working!\n";
    }
}

int main() {
    testHorizontalLine();
    return 0;
}
```

**Step 2: Add test to CMakeLists.txt (optional)**

```cmake
# At end of libs/TubeCAD.Solver/CMakeLists.txt
if(TUBECAD_BUILD_TESTS)
    add_executable(test_sketch_solver tests/test_sketch_solver.cpp)
    target_link_libraries(test_sketch_solver PRIVATE TubeCAD.Solver)
endif()
```

**Step 3: Run test**

```bash
cmake --build build --config Release --target test_sketch_solver
./build/bin/Release/test_sketch_solver.exe
```

Expected output:
```
Backend: SolveSpace
Solved: 1
DOF: 1
Message: Solved successfully
P2 after solve: (100, 0)
TEST PASSED: Horizontal constraint working!
```

**Step 4: Commit**

```bash
git add libs/TubeCAD.Solver/tests/
git add libs/TubeCAD.Solver/CMakeLists.txt
git commit -m "test(solver): add SolveSpace integration test

- Test horizontal constraint on line
- Verify point positions update after solve

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Verification Checklist

Sau khi hoàn thành Phase A:

- [ ] SolveSpace cloned vào `libs/TubeCAD.Solver/thirdparty/solvespace/`
- [ ] Build với `-DTUBECAD_USE_SOLVESPACE=ON` thành công
- [ ] `solver.hasSolveSpaceBackend()` returns `true`
- [ ] Horizontal constraint test passes (P2.y = 0)
- [ ] DOF calculated correctly by SolveSpace

---

## Next Phase

Sau khi Phase A hoàn thành, tiếp tục với **Phase B: Sketch Enhancement** để:
- Sketch → TopoDS_Wire conversion
- Profile validation
- Constraint visualization
