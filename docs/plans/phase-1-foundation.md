# Phase 1: Foundation Setup

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this phase.
>
> Read `00-MASTER-PLAN.md` for context. This file contains only Phase 1 tasks.

**Goal:** Thiết lập cấu trúc thư mục 7-layer, build TubeCAD.Geometry và TubeCAD.Solver, integrate SolveSpace.

**Dependencies:** Phase 0 complete (feature flags setup)

**Milestone M1:** All libs build, basic unit tests pass, SolveSpace solves simple constraint

---

## SolveSpace Build Instructions

### Windows Build

```bash
# Prerequisites
# - Visual Studio 2019+ with C++ workload
# - CMake 3.20+
# - Git

# Clone SolveSpace
cd libs/TubeCAD.Solver/thirdparty
git clone https://github.com/solvespace/solvespace.git
cd solvespace
git checkout v3.1  # Stable release

# Configure for library-only build (no GUI)
mkdir build && cd build
cmake .. -G "Visual Studio 17 2022" -A x64 \
    -DENABLE_GUI=OFF \
    -DENABLE_CLI=OFF \
    -DENABLE_TESTS=OFF

# Build
cmake --build . --config Release --target slvs

# Library will be at:
# build/src/Release/slvs.lib
```

### CMake Integration

```cmake
# libs/TubeCAD.Solver/CMakeLists.txt

# Option 1: Build from source (recommended)
if(NOT TARGET slvs)
    set(ENABLE_GUI OFF CACHE BOOL "" FORCE)
    set(ENABLE_CLI OFF CACHE BOOL "" FORCE)
    set(ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory(thirdparty/solvespace EXCLUDE_FROM_ALL)
endif()

# Option 2: Use pre-built library
# set(SOLVESPACE_LIB_DIR "path/to/solvespace/build/src/Release")
# find_library(SLVS_LIBRARY slvs PATHS ${SOLVESPACE_LIB_DIR})
```

### License Implications

```
SolveSpace: GPL v3
    ↓
TubeCAD.Solver: GPL v3 (links to SolveSpace)
    ↓
TubeCAD.* (all layers): GPL v3 (transitively)
    ↓
TubeCAD Application: GPL v3

Implications:
- Source code must be available
- Derivative works must be GPL v3
- OK for internal use
- OK for commercial use (with source distribution)
```

---

## Task 1.1: Tạo cấu trúc thư mục mới

**Files:**
- Create: `libs/TubeCAD.Geometry/CMakeLists.txt`
- Create: `libs/TubeCAD.Solver/CMakeLists.txt`
- Create: `libs/TubeCAD.Parametric/CMakeLists.txt`
- Create: `libs/TubeCAD.Model/CMakeLists.txt`
- Create: `libs/TubeCAD.Viewer/CMakeLists.txt`
- Create: `libs/TubeCAD.UI/CMakeLists.txt`
- Create: `apps/TubeCAD/CMakeLists.txt`

**Step 1: Tạo thư mục structure**

```bash
# Geometry layer
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Curves
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Surfaces
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Solids
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Operations
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/IO
mkdir -p libs/TubeCAD.Geometry/src

# Solver layer
mkdir -p libs/TubeCAD.Solver/include/TubeCAD/Solver/Sketch
mkdir -p libs/TubeCAD.Solver/include/TubeCAD/Solver/Assembly
mkdir -p libs/TubeCAD.Solver/src
mkdir -p libs/TubeCAD.Solver/thirdparty

# Parametric layer
mkdir -p libs/TubeCAD.Parametric/include/TubeCAD/Parametric
mkdir -p libs/TubeCAD.Parametric/src

# Model layer
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Documents
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Sketch
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Features
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Features/Tube
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Assembly
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Drawing
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Common
mkdir -p libs/TubeCAD.Model/src

# Viewer layer
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Core
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/TubeTools
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/FeatureTools
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Renderers
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes
mkdir -p libs/TubeCAD.Viewer/src

# UI layer
mkdir -p libs/TubeCAD.UI/include/TubeCAD/UI/Panels
mkdir -p libs/TubeCAD.UI/include/TubeCAD/UI/Dialogs
mkdir -p libs/TubeCAD.UI/include/TubeCAD/UI/Widgets
mkdir -p libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars
mkdir -p libs/TubeCAD.UI/src

# App layer
mkdir -p apps/TubeCAD/include/Commands/Sketch
mkdir -p apps/TubeCAD/include/Commands/Feature
mkdir -p apps/TubeCAD/include/Commands/Tube
mkdir -p apps/TubeCAD/include/Commands/Assembly
mkdir -p apps/TubeCAD/include/Actions
mkdir -p apps/TubeCAD/include/Settings
mkdir -p apps/TubeCAD/src
mkdir -p apps/TubeCAD/resources/icons
mkdir -p apps/TubeCAD/resources/styles
mkdir -p apps/TubeCAD/resources/templates

# Tests
mkdir -p tests/Geometry
mkdir -p tests/Solver
mkdir -p tests/Parametric
mkdir -p tests/Model
mkdir -p tests/Viewer
mkdir -p tests/Integration
```

**Step 2: Commit structure**

```bash
git add libs/ apps/ tests/
git commit -m "chore: create 7-layer modular architecture structure

- TubeCAD.Geometry: OCCT wrapper layer
- TubeCAD.Solver: SolveSpace constraint solver
- TubeCAD.Parametric: Dependency graph and recompute engine
- TubeCAD.Model: Part, Assembly, Drawing documents
- TubeCAD.Viewer: VTK visualization and tools
- TubeCAD.UI: Qt panels and dialogs
- TubeCAD.App: Main application

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 1.2: Setup CMakeLists.txt cho TubeCAD.Geometry

**Files:**
- Create: `libs/TubeCAD.Geometry/CMakeLists.txt`
- Create: `libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Vector3.h`
- Create: `libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Point3.h`
- Create: `libs/TubeCAD.Geometry/src/Math/Vector3.cpp`
- Create: `libs/TubeCAD.Geometry/src/Math/Point3.cpp`

**Step 1: Viết CMakeLists.txt**

```cmake
# libs/TubeCAD.Geometry/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Geometry LANGUAGES CXX)

set(GEOMETRY_SOURCES
    src/Math/Vector3.cpp
    src/Math/Point3.cpp
    src/Math/Matrix4.cpp
    src/Math/Plane.cpp
    src/Curves/Line.cpp
    src/Curves/Arc.cpp
    src/Curves/Circle.cpp
    src/Solids/Box.cpp
    src/Solids/Cylinder.cpp
    src/Solids/BRepSolid.cpp
    src/Solids/TubeSweep.cpp
    src/Operations/BooleanOps.cpp
    src/Operations/FilletOps.cpp
    src/Operations/SweepOps.cpp
    src/IO/StepIO.cpp
    src/IO/StlIO.cpp
)

set(GEOMETRY_HEADERS
    include/TubeCAD/Geometry/Math/Vector3.h
    include/TubeCAD/Geometry/Math/Point3.h
    include/TubeCAD/Geometry/Math/Matrix4.h
    include/TubeCAD/Geometry/Math/Plane.h
    include/TubeCAD/Geometry/Curves/ICurve.h
    include/TubeCAD/Geometry/Curves/Line.h
    include/TubeCAD/Geometry/Curves/Arc.h
    include/TubeCAD/Geometry/Curves/Circle.h
    include/TubeCAD/Geometry/Solids/ISolid.h
    include/TubeCAD/Geometry/Solids/Box.h
    include/TubeCAD/Geometry/Solids/Cylinder.h
    include/TubeCAD/Geometry/Solids/BRepSolid.h
    include/TubeCAD/Geometry/Solids/TubeSweep.h
    include/TubeCAD/Geometry/Operations/BooleanOps.h
    include/TubeCAD/Geometry/Operations/FilletOps.h
    include/TubeCAD/Geometry/Operations/SweepOps.h
    include/TubeCAD/Geometry/IO/StepIO.h
    include/TubeCAD/Geometry/IO/StlIO.h
)

add_library(TubeCAD.Geometry STATIC ${GEOMETRY_SOURCES} ${GEOMETRY_HEADERS})

target_include_directories(TubeCAD.Geometry
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${OpenCASCADE_INCLUDE_DIR}
        ${EIGEN3_INCLUDE_DIR}
)

target_link_libraries(TubeCAD.Geometry
    PRIVATE
        TKernel TKMath TKG2d TKG3d TKGeomBase TKGeomAlgo
        TKBRep TKTopAlgo TKPrim TKShHealing TKOffset TKFillet TKBool
        TKDESTEP TKDESTL TKDEIGES TKDE TKXSBase
        Eigen3::Eigen
)

set_target_properties(TubeCAD.Geometry PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
```

**Step 2: Viết Vector3.h wrapper**

```cpp
// libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Vector3.h
#pragma once

#include <gp_Vec.hxx>
#include <cmath>

namespace TubeCAD::Geometry {

/**
 * @brief 3D Vector wrapper around gp_Vec
 *
 * Provides simpler API than raw OpenCASCADE.
 */
class Vector3 {
public:
    Vector3() : m_vec(0, 0, 0) {}
    Vector3(double x, double y, double z) : m_vec(x, y, z) {}
    explicit Vector3(const gp_Vec& vec) : m_vec(vec) {}

    // Accessors
    double x() const { return m_vec.X(); }
    double y() const { return m_vec.Y(); }
    double z() const { return m_vec.Z(); }

    void setX(double x) { m_vec.SetX(x); }
    void setY(double y) { m_vec.SetY(y); }
    void setZ(double z) { m_vec.SetZ(z); }

    // Operations
    double length() const { return m_vec.Magnitude(); }
    double lengthSquared() const { return m_vec.SquareMagnitude(); }

    Vector3 normalized() const {
        gp_Vec n = m_vec.Normalized();
        return Vector3(n);
    }

    void normalize() {
        m_vec.Normalize();
    }

    double dot(const Vector3& other) const {
        return m_vec.Dot(other.m_vec);
    }

    Vector3 cross(const Vector3& other) const {
        return Vector3(m_vec.Crossed(other.m_vec));
    }

    double angle(const Vector3& other) const {
        return m_vec.Angle(other.m_vec);
    }

    // Operators
    Vector3 operator+(const Vector3& other) const {
        return Vector3(m_vec.Added(other.m_vec));
    }

    Vector3 operator-(const Vector3& other) const {
        return Vector3(m_vec.Subtracted(other.m_vec));
    }

    Vector3 operator*(double scalar) const {
        return Vector3(m_vec.Multiplied(scalar));
    }

    Vector3 operator/(double scalar) const {
        return Vector3(m_vec.Divided(scalar));
    }

    Vector3& operator+=(const Vector3& other) {
        m_vec.Add(other.m_vec);
        return *this;
    }

    Vector3& operator-=(const Vector3& other) {
        m_vec.Subtract(other.m_vec);
        return *this;
    }

    Vector3& operator*=(double scalar) {
        m_vec.Multiply(scalar);
        return *this;
    }

    bool operator==(const Vector3& other) const {
        return m_vec.IsEqual(other.m_vec, 1e-10, 1e-10);
    }

    // OCCT interop
    const gp_Vec& toOcct() const { return m_vec; }
    gp_Vec& toOcct() { return m_vec; }

    // Static helpers
    static Vector3 unitX() { return Vector3(1, 0, 0); }
    static Vector3 unitY() { return Vector3(0, 1, 0); }
    static Vector3 unitZ() { return Vector3(0, 0, 1); }
    static Vector3 zero() { return Vector3(0, 0, 0); }

private:
    gp_Vec m_vec;
};

// Non-member operators
inline Vector3 operator*(double scalar, const Vector3& vec) {
    return vec * scalar;
}

} // namespace TubeCAD::Geometry
```

**Step 3: Viết Point3.h wrapper**

```cpp
// libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Point3.h
#pragma once

#include "Vector3.h"
#include <gp_Pnt.hxx>

namespace TubeCAD::Geometry {

/**
 * @brief 3D Point wrapper around gp_Pnt
 */
class Point3 {
public:
    Point3() : m_pnt(0, 0, 0) {}
    Point3(double x, double y, double z) : m_pnt(x, y, z) {}
    explicit Point3(const gp_Pnt& pnt) : m_pnt(pnt) {}

    // Accessors
    double x() const { return m_pnt.X(); }
    double y() const { return m_pnt.Y(); }
    double z() const { return m_pnt.Z(); }

    void setX(double x) { m_pnt.SetX(x); }
    void setY(double y) { m_pnt.SetY(y); }
    void setZ(double z) { m_pnt.SetZ(z); }

    // Operations
    double distanceTo(const Point3& other) const {
        return m_pnt.Distance(other.m_pnt);
    }

    double distanceSquaredTo(const Point3& other) const {
        return m_pnt.SquareDistance(other.m_pnt);
    }

    Point3 midpoint(const Point3& other) const {
        return Point3(
            (x() + other.x()) / 2.0,
            (y() + other.y()) / 2.0,
            (z() + other.z()) / 2.0
        );
    }

    // Point + Vector = Point
    Point3 operator+(const Vector3& vec) const {
        return Point3(m_pnt.Translated(vec.toOcct()));
    }

    Point3& operator+=(const Vector3& vec) {
        m_pnt.Translate(vec.toOcct());
        return *this;
    }

    // Point - Point = Vector
    Vector3 operator-(const Point3& other) const {
        return Vector3(
            x() - other.x(),
            y() - other.y(),
            z() - other.z()
        );
    }

    // Point - Vector = Point
    Point3 operator-(const Vector3& vec) const {
        return Point3(
            x() - vec.x(),
            y() - vec.y(),
            z() - vec.z()
        );
    }

    bool operator==(const Point3& other) const {
        return m_pnt.IsEqual(other.m_pnt, 1e-10);
    }

    // OCCT interop
    const gp_Pnt& toOcct() const { return m_pnt; }
    gp_Pnt& toOcct() { return m_pnt; }

    // Static helpers
    static Point3 origin() { return Point3(0, 0, 0); }

private:
    gp_Pnt m_pnt;
};

} // namespace TubeCAD::Geometry
```

**Step 4: Commit**

```bash
git add libs/TubeCAD.Geometry/
git commit -m "feat(geometry): add TubeCAD.Geometry library with OCCT wrappers

- Vector3: gp_Vec wrapper with simplified API
- Point3: gp_Pnt wrapper with simplified API
- CMake setup for static library

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 1.3: Integrate SolveSpace vào TubeCAD.Solver

**Files:**
- Create: `libs/TubeCAD.Solver/CMakeLists.txt`
- Create: `libs/TubeCAD.Solver/include/TubeCAD/Solver/Sketch/SketchSolver.h`
- Create: `libs/TubeCAD.Solver/src/Sketch/SketchSolver.cpp`

**Step 1: Clone SolveSpace (nếu chưa có)**

```bash
cd libs/TubeCAD.Solver/thirdparty
git clone https://github.com/solvespace/solvespace.git
cd solvespace && git checkout v3.1
```

**Step 2: Viết CMakeLists.txt**

```cmake
# libs/TubeCAD.Solver/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Solver LANGUAGES CXX)

# Build SolveSpace from source
if(NOT TARGET slvs)
    set(ENABLE_GUI OFF CACHE BOOL "" FORCE)
    set(ENABLE_CLI OFF CACHE BOOL "" FORCE)
    set(ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory(thirdparty/solvespace EXCLUDE_FROM_ALL)
endif()

set(SOLVER_SOURCES
    src/Sketch/SketchSolver.cpp
)

set(SOLVER_HEADERS
    include/TubeCAD/Solver/Sketch/SketchSolver.h
)

add_library(TubeCAD.Solver STATIC ${SOLVER_SOURCES} ${SOLVER_HEADERS})

target_include_directories(TubeCAD.Solver
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        thirdparty/solvespace/include
)

target_link_libraries(TubeCAD.Solver
    PRIVATE slvs
    PUBLIC TubeCAD.Geometry
)

set_target_properties(TubeCAD.Solver PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
```

**Step 3: Viết SketchSolver.h (basic interface)**

```cpp
// libs/TubeCAD.Solver/include/TubeCAD/Solver/Sketch/SketchSolver.h
#pragma once

#include <TubeCAD/Geometry/Math/Point3.h>
#include <vector>
#include <memory>

namespace TubeCAD::Solver {

enum class ConstraintType {
    Coincident,
    Horizontal,
    Vertical,
    Parallel,
    Perpendicular,
    Equal,
    Distance,
    Angle,
    PointOnLine,
    PointOnCircle,
    Tangent,
    Fixed
};

struct ConstraintResult {
    bool solved;
    int dof;  // Degrees of freedom remaining
    std::string message;
};

/**
 * @brief 2D Sketch constraint solver wrapper for SolveSpace
 */
class SketchSolver {
public:
    SketchSolver();
    ~SketchSolver();

    // Entity management
    int addPoint(double x, double y);
    int addLine(int startPointId, int endPointId);
    int addCircle(int centerPointId, double radius);
    int addArc(int centerPointId, int startPointId, int endPointId);

    // Constraint management
    int addConstraint(ConstraintType type, int entity1, int entity2 = -1, double value = 0.0);
    void removeConstraint(int constraintId);

    // Solving
    ConstraintResult solve();

    // Results
    Geometry::Point3 getPoint(int pointId) const;
    double getRadius(int circleId) const;

    // State
    int degreesOfFreedom() const;
    void clear();

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::Solver
```

**Step 4: Commit**

```bash
git add libs/TubeCAD.Solver/
git commit -m "feat(solver): add TubeCAD.Solver with SolveSpace integration

- SketchSolver: 2D constraint solver wrapper
- SolveSpace v3.1 as library dependency
- GPL v3 license (required by SolveSpace)

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 1.4: Setup TubeCAD.Parametric

**Files:**
- Create: `libs/TubeCAD.Parametric/CMakeLists.txt`
- Create: `libs/TubeCAD.Parametric/include/TubeCAD/Parametric/IParametricObject.h`
- Create: `libs/TubeCAD.Parametric/include/TubeCAD/Parametric/DependencyGraph.h`
- Create: `libs/TubeCAD.Parametric/include/TubeCAD/Parametric/TransactionManager.h`

**Step 1: Viết CMakeLists.txt**

```cmake
# libs/TubeCAD.Parametric/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Parametric LANGUAGES CXX)

set(PARAMETRIC_SOURCES
    src/DependencyGraph.cpp
    src/RecomputeEngine.cpp
    src/TransactionManager.cpp
    src/AsyncRecompute.cpp
)

set(PARAMETRIC_HEADERS
    include/TubeCAD/Parametric/IParametricObject.h
    include/TubeCAD/Parametric/DependencyGraph.h
    include/TubeCAD/Parametric/RecomputeEngine.h
    include/TubeCAD/Parametric/TransactionManager.h
    include/TubeCAD/Parametric/AsyncRecompute.h
)

add_library(TubeCAD.Parametric STATIC ${PARAMETRIC_SOURCES} ${PARAMETRIC_HEADERS})

target_include_directories(TubeCAD.Parametric
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.Parametric
    PUBLIC
        TubeCAD.Geometry
        Qt6::Core
)

set_target_properties(TubeCAD.Parametric PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
)
```

**Step 2: Viết IParametricObject.h**

```cpp
// libs/TubeCAD.Parametric/include/TubeCAD/Parametric/IParametricObject.h
#pragma once

#include <QString>
#include <vector>

namespace TubeCAD::Parametric {

class DependencyGraph;

/**
 * @brief Base interface for all parametric objects
 *
 * Objects that participate in the parametric dependency graph
 * must implement this interface.
 */
class IParametricObject {
public:
    virtual ~IParametricObject() = default;

    /**
     * @brief Unique identifier within the document
     */
    virtual int id() const = 0;

    /**
     * @brief User-visible name
     */
    virtual QString name() const = 0;
    virtual void setName(const QString& name) = 0;

    /**
     * @brief Type name for serialization
     */
    virtual QString typeName() const = 0;

    /**
     * @brief List of objects this object depends on
     */
    virtual std::vector<int> dependencies() const = 0;

    /**
     * @brief Recompute this object's state
     * Called by RecomputeEngine when dependencies change.
     * @return true if recompute succeeded
     */
    virtual bool recompute() = 0;

    /**
     * @brief Check if object needs recompute
     */
    virtual bool isDirty() const = 0;
    virtual void setDirty(bool dirty) = 0;

    /**
     * @brief Check if object is in valid state
     */
    virtual bool isValid() const = 0;

    /**
     * @brief Error message if invalid
     */
    virtual QString errorMessage() const = 0;
};

} // namespace TubeCAD::Parametric
```

**Step 3: Viết DependencyGraph.h**

```cpp
// libs/TubeCAD.Parametric/include/TubeCAD/Parametric/DependencyGraph.h
#pragma once

#include <QObject>
#include <memory>
#include <vector>
#include <unordered_map>

namespace TubeCAD::Parametric {

class IParametricObject;

/**
 * @brief Manages dependency relationships between parametric objects
 *
 * Maintains a DAG (Directed Acyclic Graph) of object dependencies.
 * Provides topological sort for recompute order.
 */
class DependencyGraph : public QObject {
    Q_OBJECT

public:
    explicit DependencyGraph(QObject* parent = nullptr);
    ~DependencyGraph();

    /**
     * @brief Add object to graph
     */
    void addObject(IParametricObject* object);

    /**
     * @brief Remove object from graph
     */
    void removeObject(int objectId);

    /**
     * @brief Get object by ID
     */
    IParametricObject* object(int id) const;

    /**
     * @brief Get all objects
     */
    std::vector<IParametricObject*> allObjects() const;

    /**
     * @brief Update dependencies for object
     */
    void updateDependencies(int objectId);

    /**
     * @brief Get objects that depend on given object
     */
    std::vector<int> dependents(int objectId) const;

    /**
     * @brief Get topologically sorted order for recompute
     * Objects with no dependencies come first.
     */
    std::vector<int> recomputeOrder() const;

    /**
     * @brief Get objects that need recompute (dirty and their dependents)
     */
    std::vector<int> dirtyObjects() const;

    /**
     * @brief Mark object and all dependents as dirty
     */
    void markDirty(int objectId);

    /**
     * @brief Check for circular dependencies
     */
    bool hasCircularDependency() const;

    /**
     * @brief Clear all objects
     */
    void clear();

signals:
    void objectAdded(int objectId);
    void objectRemoved(int objectId);
    void dependenciesChanged(int objectId);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::Parametric
```

**Step 4: Commit**

```bash
git add libs/TubeCAD.Parametric/
git commit -m "feat(parametric): add TubeCAD.Parametric with dependency graph

- IParametricObject: Base interface for parametric objects
- DependencyGraph: DAG for dependency tracking
- Topological sort for recompute order

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 1.5: Update Root CMakeLists.txt

**Files:**
- Modify: `CMakeLists.txt` (root)

**Step 1: Add subdirectories for new libraries**

```cmake
# Add after existing add_subdirectory calls

# === TubeCAD Modular Libraries ===
option(TUBECAD_BUILD_NEW_LIBS "Build new modular TubeCAD libraries" OFF)

if(TUBECAD_BUILD_NEW_LIBS)
    add_subdirectory(libs/TubeCAD.Geometry)
    add_subdirectory(libs/TubeCAD.Solver)
    add_subdirectory(libs/TubeCAD.Parametric)
    add_subdirectory(libs/TubeCAD.Model)
    add_subdirectory(libs/TubeCAD.Viewer)
    add_subdirectory(libs/TubeCAD.UI)
endif()

# Tests
option(TUBECAD_BUILD_TESTS "Build TubeCAD unit tests" OFF)

if(TUBECAD_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
```

**Step 2: Add feature flag for incremental migration**

```cmake
# Feature flags for gradual migration
option(TUBECAD_USE_NEW_GEOMETRY "Use new TubeCAD.Geometry layer" OFF)
option(TUBECAD_USE_NEW_VIEWER "Use new TubeCAD.Viewer layer" OFF)
option(TUBECAD_USE_NEW_MODEL "Use new TubeCAD.Model layer" OFF)

if(TUBECAD_USE_NEW_GEOMETRY)
    add_compile_definitions(TUBECAD_NEW_GEOMETRY=1)
endif()

if(TUBECAD_USE_NEW_VIEWER)
    add_compile_definitions(TUBECAD_NEW_VIEWER=1)
endif()

if(TUBECAD_USE_NEW_MODEL)
    add_compile_definitions(TUBECAD_NEW_MODEL=1)
endif()
```

**Step 3: Commit**

```bash
git add CMakeLists.txt
git commit -m "build: add CMake options for modular TubeCAD libraries

- TUBECAD_BUILD_NEW_LIBS: Enable building new libraries
- TUBECAD_BUILD_TESTS: Enable unit tests
- Feature flags for incremental migration

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Verification Checklist

### M1: Foundation Complete

After completing Phase 1, verify:

- [ ] `cmake -B build -DTUBECAD_BUILD_NEW_LIBS=ON` succeeds
- [ ] `cmake --build build --target TubeCAD.Geometry` succeeds
- [ ] `cmake --build build --target TubeCAD.Solver` succeeds (SolveSpace builds)
- [ ] `cmake --build build --target TubeCAD.Parametric` succeeds
- [ ] Basic unit test for Vector3/Point3 passes
- [ ] Basic unit test for SketchSolver passes (2 lines + perpendicular constraint)
- [ ] Basic unit test for DependencyGraph passes (add 10 objects, check order)

### Test Commands

```bash
# Configure with new libraries
cmake -B build -G "Visual Studio 17 2022" -A x64 \
    -DTUBECAD_BUILD_NEW_LIBS=ON \
    -DTUBECAD_BUILD_TESTS=ON

# Build foundation libraries
cmake --build build --config Release --target TubeCAD.Geometry
cmake --build build --config Release --target TubeCAD.Solver
cmake --build build --config Release --target TubeCAD.Parametric

# Run tests
ctest --test-dir build -C Release --output-on-failure
```

---

## Next Phase

After completing Phase 1, proceed to `phase-2-model-layer.md` for:
- Task 2.1: Sketch entities (SketchPoint, SketchLine, SketchCircle, SketchArc)
- Task 2.2: Feature system (IFeature, ExtrudeFeature, SweepFeature)
- Task 2.3: TubeFeature (migrate from legacy TubeMember)
