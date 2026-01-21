# Phase 2: Model Layer - Sketch & Features

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this phase.
>
> Read `00-MASTER-PLAN.md` for context. This file contains only Phase 2 tasks.

**Goal:** Implement Sketch entities, Feature system, và TubeFeature để hỗ trợ cả 2 workflows.

**Dependencies:** Phase 1 complete (Geometry, Solver, Parametric libraries build)

**Milestone M2:** Create PartDocument, add Sketch, Extrude, TubeFeature produces same output as legacy

---

## Task 2.1: Implement Sketch Entities

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/ISketchEntity.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchPoint.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchLine.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchCircle.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchArc.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/Sketch.h`

**Step 1: Viết ISketchEntity.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/ISketchEntity.h
#pragma once

#include <QString>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

/**
 * @brief Entity type enumeration
 */
enum class SketchEntityType {
    Point,
    Line,
    Circle,
    Arc,
    Spline,
    Rectangle
};

/**
 * @brief Base interface for all sketch entities
 */
class ISketchEntity {
public:
    virtual ~ISketchEntity() = default;

    /**
     * @brief Unique ID within the sketch
     */
    virtual int id() const = 0;

    /**
     * @brief Entity type
     */
    virtual SketchEntityType type() const = 0;

    /**
     * @brief Type name for serialization
     */
    virtual QString typeName() const = 0;

    /**
     * @brief Parent sketch
     */
    virtual Sketch* sketch() const = 0;

    /**
     * @brief Is entity construction geometry (not exported)
     */
    virtual bool isConstruction() const = 0;
    virtual void setConstruction(bool construction) = 0;

    /**
     * @brief Is entity fully constrained
     */
    virtual bool isFullyConstrained() const = 0;

    /**
     * @brief Get constraint IDs on this entity
     */
    virtual std::vector<int> constraints() const = 0;

    /**
     * @brief Get bounding box
     */
    virtual void boundingBox(Geometry::Point3& min, Geometry::Point3& max) const = 0;
};

} // namespace TubeCAD::Model
```

**Step 2: Viết SketchPoint.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchPoint.h
#pragma once

#include "ISketchEntity.h"
#include <TubeCAD/Geometry/Math/Point3.h>

namespace TubeCAD::Model {

/**
 * @brief 2D Point in sketch
 */
class SketchPoint : public ISketchEntity {
public:
    SketchPoint(Sketch* parent, double x, double y);
    ~SketchPoint() override = default;

    // ISketchEntity
    int id() const override { return m_id; }
    SketchEntityType type() const override { return SketchEntityType::Point; }
    QString typeName() const override { return "SketchPoint"; }
    Sketch* sketch() const override { return m_sketch; }
    bool isConstruction() const override { return m_isConstruction; }
    void setConstruction(bool c) override { m_isConstruction = c; }
    bool isFullyConstrained() const override;
    std::vector<int> constraints() const override { return m_constraints; }
    void boundingBox(Geometry::Point3& min, Geometry::Point3& max) const override;

    // Point-specific
    double x() const { return m_x; }
    double y() const { return m_y; }
    void setX(double x) { m_x = x; }
    void setY(double y) { m_y = y; }
    void setPosition(double x, double y) { m_x = x; m_y = y; }

    Geometry::Point3 position() const;

private:
    int m_id;
    Sketch* m_sketch;
    double m_x, m_y;
    bool m_isConstruction = false;
    std::vector<int> m_constraints;

    static int s_nextId;
};

} // namespace TubeCAD::Model
```

**Step 3: Viết SketchLine.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchLine.h
#pragma once

#include "ISketchEntity.h"

namespace TubeCAD::Model {

class SketchPoint;

/**
 * @brief 2D Line segment in sketch
 */
class SketchLine : public ISketchEntity {
public:
    SketchLine(Sketch* parent, SketchPoint* start, SketchPoint* end);
    ~SketchLine() override = default;

    // ISketchEntity
    int id() const override { return m_id; }
    SketchEntityType type() const override { return SketchEntityType::Line; }
    QString typeName() const override { return "SketchLine"; }
    Sketch* sketch() const override { return m_sketch; }
    bool isConstruction() const override { return m_isConstruction; }
    void setConstruction(bool c) override { m_isConstruction = c; }
    bool isFullyConstrained() const override;
    std::vector<int> constraints() const override { return m_constraints; }
    void boundingBox(Geometry::Point3& min, Geometry::Point3& max) const override;

    // Line-specific
    SketchPoint* startPoint() const { return m_start; }
    SketchPoint* endPoint() const { return m_end; }

    double length() const;
    Geometry::Point3 midpoint() const;

    /**
     * @brief Get direction vector (normalized)
     */
    Geometry::Vector3 direction() const;

private:
    int m_id;
    Sketch* m_sketch;
    SketchPoint* m_start;
    SketchPoint* m_end;
    bool m_isConstruction = false;
    std::vector<int> m_constraints;

    static int s_nextId;
};

} // namespace TubeCAD::Model
```

**Step 4: Viết SketchCircle.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchCircle.h
#pragma once

#include "ISketchEntity.h"

namespace TubeCAD::Model {

class SketchPoint;

/**
 * @brief 2D Circle in sketch
 */
class SketchCircle : public ISketchEntity {
public:
    SketchCircle(Sketch* parent, SketchPoint* center, double radius);
    ~SketchCircle() override = default;

    // ISketchEntity
    int id() const override { return m_id; }
    SketchEntityType type() const override { return SketchEntityType::Circle; }
    QString typeName() const override { return "SketchCircle"; }
    Sketch* sketch() const override { return m_sketch; }
    bool isConstruction() const override { return m_isConstruction; }
    void setConstruction(bool c) override { m_isConstruction = c; }
    bool isFullyConstrained() const override;
    std::vector<int> constraints() const override { return m_constraints; }
    void boundingBox(Geometry::Point3& min, Geometry::Point3& max) const override;

    // Circle-specific
    SketchPoint* center() const { return m_center; }
    double radius() const { return m_radius; }
    void setRadius(double r) { m_radius = r; }

    double circumference() const;
    double area() const;

private:
    int m_id;
    Sketch* m_sketch;
    SketchPoint* m_center;
    double m_radius;
    bool m_isConstruction = false;
    std::vector<int> m_constraints;

    static int s_nextId;
};

} // namespace TubeCAD::Model
```

**Step 5: Viết SketchArc.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchArc.h
#pragma once

#include "ISketchEntity.h"

namespace TubeCAD::Model {

class SketchPoint;

/**
 * @brief 2D Arc in sketch
 */
class SketchArc : public ISketchEntity {
public:
    SketchArc(Sketch* parent, SketchPoint* center,
              SketchPoint* start, SketchPoint* end);
    ~SketchArc() override = default;

    // ISketchEntity
    int id() const override { return m_id; }
    SketchEntityType type() const override { return SketchEntityType::Arc; }
    QString typeName() const override { return "SketchArc"; }
    Sketch* sketch() const override { return m_sketch; }
    bool isConstruction() const override { return m_isConstruction; }
    void setConstruction(bool c) override { m_isConstruction = c; }
    bool isFullyConstrained() const override;
    std::vector<int> constraints() const override { return m_constraints; }
    void boundingBox(Geometry::Point3& min, Geometry::Point3& max) const override;

    // Arc-specific
    SketchPoint* center() const { return m_center; }
    SketchPoint* startPoint() const { return m_start; }
    SketchPoint* endPoint() const { return m_end; }

    double radius() const;
    double startAngle() const;
    double endAngle() const;
    double sweepAngle() const;
    double arcLength() const;

private:
    int m_id;
    Sketch* m_sketch;
    SketchPoint* m_center;
    SketchPoint* m_start;
    SketchPoint* m_end;
    bool m_isConstruction = false;
    std::vector<int> m_constraints;

    static int s_nextId;
};

} // namespace TubeCAD::Model
```

**Step 6: Viết Sketch.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/Sketch.h
#pragma once

#include <TubeCAD/Parametric/IParametricObject.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <QString>
#include <vector>
#include <memory>

namespace TubeCAD::Model {

class ISketchEntity;
class SketchPoint;
class SketchLine;
class SketchCircle;
class SketchArc;

/**
 * @brief 2D Sketch on a plane
 *
 * Contains sketch entities and constraints.
 * Uses SolveSpace for constraint solving.
 */
class Sketch : public Parametric::IParametricObject {
public:
    explicit Sketch(const Geometry::Plane& plane);
    ~Sketch() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return "Sketch"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }

    // === Plane ===
    const Geometry::Plane& plane() const { return m_plane; }
    void setPlane(const Geometry::Plane& plane);

    // === Entity Creation ===
    SketchPoint* addPoint(double x, double y);
    SketchLine* addLine(SketchPoint* start, SketchPoint* end);
    SketchLine* addLine(double x1, double y1, double x2, double y2);
    SketchCircle* addCircle(SketchPoint* center, double radius);
    SketchCircle* addCircle(double cx, double cy, double radius);
    SketchArc* addArc(SketchPoint* center, SketchPoint* start, SketchPoint* end);

    // === Entity Management ===
    bool removeEntity(int entityId);
    ISketchEntity* entity(int id) const;
    const std::vector<std::unique_ptr<ISketchEntity>>& entities() const { return m_entities; }
    int entityCount() const { return static_cast<int>(m_entities.size()); }

    // === Constraint Management ===
    int addCoincidentConstraint(int entity1, int entity2);
    int addHorizontalConstraint(int lineId);
    int addVerticalConstraint(int lineId);
    int addPerpendicularConstraint(int line1, int line2);
    int addParallelConstraint(int line1, int line2);
    int addEqualConstraint(int entity1, int entity2);
    int addFixedConstraint(int pointId);
    int addDistanceConstraint(int entity1, int entity2, double distance);
    int addAngleConstraint(int line1, int line2, double angle);

    bool removeConstraint(int constraintId);

    // === Solving ===
    bool solve();
    int degreesOfFreedom() const;
    bool isFullyConstrained() const { return degreesOfFreedom() == 0; }

    // === Geometry Output ===

    /**
     * @brief Get edges as OCCT wire for sweep operations
     */
    TopoDS_Wire toWire() const;

    /**
     * @brief Check if sketch forms a closed profile
     */
    bool isClosed() const;

private:
    int m_id;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;

    Geometry::Plane m_plane;
    std::vector<std::unique_ptr<ISketchEntity>> m_entities;
    std::unique_ptr<Solver::SketchSolver> m_solver;

    static int s_nextId;
};

} // namespace TubeCAD::Model
```

**Step 7: Commit**

```bash
git add libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/
git commit -m "feat(model): add Sketch entities with constraint support

- ISketchEntity: Base interface for sketch entities
- SketchPoint, SketchLine, SketchCircle, SketchArc: Entity types
- Sketch: Container with SolveSpace constraint solver
- Constraint types: coincident, horizontal, vertical, perpendicular, etc.

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 2.2: Implement Feature System

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/IFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/SketchBasedFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/ExtrudeFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/RevolveFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/SweepFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/FilletFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/Tube/TubeFeature.h`

**Step 1: Viết IFeature.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Features/IFeature.h
#pragma once

#include <TubeCAD/Parametric/IParametricObject.h>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

/**
 * @brief Base interface for all features
 *
 * Features are parametric objects that produce geometry.
 */
class IFeature : public Parametric::IParametricObject {
public:
    virtual ~IFeature() = default;

    /**
     * @brief Get the output shape
     */
    virtual const TopoDS_Shape& shape() const = 0;

    /**
     * @brief Check if feature has valid output geometry
     */
    virtual bool hasShape() const = 0;

    /**
     * @brief Feature is suppressed (excluded from model)
     */
    virtual bool isSuppressed() const = 0;
    virtual void setSuppressed(bool suppressed) = 0;
};

} // namespace TubeCAD::Model
```

**Step 2: Viết TubeFeature.h (Tube-specific)**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Features/Tube/TubeFeature.h
#pragma once

#include "../IFeature.h"
#include <TubeCAD/Geometry/Solids/TubeSweep.h>
#include <QString>
#include <memory>

// Forward declarations
class TubeCenterline;

namespace TubeCAD::Model {

class Sketch;

/**
 * @brief Tube workflow state (from existing TubeState)
 */
enum class TubeState {
    DRAWING,    // Actively being drawn
    FINISHED,   // Centerline complete
    BUILT,      // Solid generated
    TRIMMED     // Intersections cut
};

/**
 * @brief Feature that creates a tube solid
 *
 * Supports two creation modes:
 * - FromSketch: 2D profile + path (Workflow A)
 * - FromCenterline: Interactive 3D drawing (Workflow B)
 */
class TubeFeature : public IFeature {
public:
    enum class CreationMode {
        FromSketch,      // Workflow A
        FromCenterline   // Workflow B (existing)
    };

    TubeFeature();
    ~TubeFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return "TubeFeature"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }

    // === IFeature ===
    const TopoDS_Shape& shape() const override { return m_solidShape; }
    bool hasShape() const override { return !m_solidShape.IsNull(); }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    // === Tube Parameters ===
    double outerDiameter() const { return m_outerDiameter; }
    void setOuterDiameter(double od);

    double wallThickness() const { return m_wallThickness; }
    void setWallThickness(double wt);

    // === Creation Mode ===
    CreationMode creationMode() const { return m_creationMode; }

    // Mode A: From Sketch
    void setProfileSketch(Sketch* profile);
    void setPathSketch(Sketch* path);
    Sketch* profileSketch() const { return m_profileSketch; }
    Sketch* pathSketch() const { return m_pathSketch; }

    // Mode B: From Centerline (3D interactive - EXISTING WORKFLOW)
    void setCenterline(TubeCenterline* centerline);
    TubeCenterline* centerline() const { return m_centerline; }

    // === Tube State ===
    TubeState state() const { return m_state; }
    void setState(TubeState state);

    // === Trimmed Shape (for intersections) ===
    const TopoDS_Shape& trimmedShape() const { return m_trimmedShape; }
    void setTrimmedShape(const TopoDS_Shape& shape);
    bool hasTrimmedShape() const { return !m_trimmedShape.IsNull(); }

    // === Part Number (for BOM) ===
    QString partNumber() const { return m_partNumber; }
    void setPartNumber(const QString& pn) { m_partNumber = pn; }

private:
    bool executeFromSketch();
    bool executeFromCenterline();

    int m_id;
    QString m_name;
    QString m_partNumber;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    CreationMode m_creationMode = CreationMode::FromCenterline;

    // Mode A
    Sketch* m_profileSketch = nullptr;
    Sketch* m_pathSketch = nullptr;

    // Mode B
    TubeCenterline* m_centerline = nullptr;

    // Parameters
    double m_outerDiameter = 50.8;  // 2" default
    double m_wallThickness = 3.0;

    // State
    TubeState m_state = TubeState::DRAWING;

    // Output
    TopoDS_Shape m_solidShape;
    TopoDS_Shape m_trimmedShape;

    static int s_nextId;
};

} // namespace TubeCAD::Model
```

**Step 3: Commit**

```bash
git add libs/TubeCAD.Model/include/TubeCAD/Model/Features/
git commit -m "feat(model): add Feature system with TubeFeature

- IFeature: Base interface for all features
- TubeFeature: Tube creation with dual workflow support
  - FromSketch: 2D profile + path
  - FromCenterline: Interactive 3D drawing (existing workflow)
- TubeState: Workflow state machine

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 2.3: Implement PartDocument

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/IDocument.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h`
- Create: `libs/TubeCAD.Model/src/Documents/PartDocument.cpp`

**Step 1: Viết IDocument.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/IDocument.h
#pragma once

#include <QString>
#include <QObject>

namespace TubeCAD::Model {

/**
 * @brief Document type enumeration
 */
enum class DocumentType {
    Part,
    Assembly,
    Drawing
};

/**
 * @brief Base interface for all documents
 */
class IDocument : public QObject {
    Q_OBJECT

public:
    explicit IDocument(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~IDocument() = default;

    virtual DocumentType type() const = 0;
    virtual QString typeName() const = 0;

    virtual QString name() const = 0;
    virtual void setName(const QString& name) = 0;

    virtual QString filePath() const = 0;
    virtual void setFilePath(const QString& path) = 0;

    virtual bool isModified() const = 0;
    virtual void setModified(bool modified) = 0;

    virtual bool save() = 0;
    virtual bool saveAs(const QString& path) = 0;
    virtual bool load(const QString& path) = 0;

    virtual bool exportSTEP(const QString& path) const = 0;
    virtual bool exportSTL(const QString& path) const = 0;

signals:
    void modified();
    void saved();
    void loaded();
    void nameChanged(const QString& name);
};

} // namespace TubeCAD::Model
```

**Step 2: Viết PartDocument.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h
#pragma once

#include "IDocument.h"
#include <TubeCAD/Parametric/DependencyGraph.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <vector>
#include <memory>

class TopoDS_Shape;

namespace TubeCAD::Model {

class IFeature;
class Sketch;
class TubeFeature;

/**
 * @brief Part document - contains features that build a single part
 *
 * Manages:
 * - Feature tree (ordered list of features)
 * - Dependency graph
 * - Recompute engine
 * - Combined output shape
 */
class PartDocument : public IDocument {
    Q_OBJECT

public:
    explicit PartDocument(QObject* parent = nullptr);
    ~PartDocument() override;

    // === IDocument ===
    DocumentType type() const override { return DocumentType::Part; }
    QString typeName() const override { return "Part"; }

    QString name() const override { return m_name; }
    void setName(const QString& name) override;

    QString filePath() const override { return m_filePath; }
    void setFilePath(const QString& path) override { m_filePath = path; }

    bool isModified() const override { return m_isModified; }
    void setModified(bool modified) override;

    bool save() override;
    bool saveAs(const QString& path) override;
    bool load(const QString& path) override;

    bool exportSTEP(const QString& path) const override;
    bool exportSTL(const QString& path) const override;

    // === Feature Management ===

    /**
     * @brief Add a feature to the document
     */
    void addFeature(std::unique_ptr<IFeature> feature);

    /**
     * @brief Remove a feature by ID
     */
    bool removeFeature(int featureId);

    /**
     * @brief Get feature by ID
     */
    IFeature* feature(int id) const;

    /**
     * @brief Get all features (ordered)
     */
    const std::vector<std::unique_ptr<IFeature>>& features() const { return m_features; }

    /**
     * @brief Get feature count
     */
    int featureCount() const { return static_cast<int>(m_features.size()); }

    // === Tube-Specific (for RollCageProject compatibility) ===

    /**
     * @brief Add a new tube feature
     */
    TubeFeature* addTube(const QString& name);

    /**
     * @brief Get all tube features
     */
    std::vector<TubeFeature*> tubeFeatures() const;

    /**
     * @brief Build all tube solids
     */
    bool buildAllTubes();

    // === Sketch Management ===

    /**
     * @brief Add a sketch on a plane
     */
    Sketch* addSketch(const Geometry::Plane& plane);

    /**
     * @brief Get all sketches
     */
    std::vector<Sketch*> sketches() const;

    // === Recompute ===

    /**
     * @brief Recompute all dirty features
     */
    void recompute();

    /**
     * @brief Force recompute all features
     */
    void rebuild();

    // === Combined Shape ===

    /**
     * @brief Get combined shape of all features
     */
    const TopoDS_Shape& shape() const { return m_combinedShape; }

signals:
    void featureAdded(int featureId);
    void featureRemoved(int featureId);
    void featureModified(int featureId);
    void recomputeStarted();
    void recomputeFinished();

private:
    void updateCombinedShape();

    QString m_name;
    QString m_filePath;
    bool m_isModified = false;

    std::vector<std::unique_ptr<IFeature>> m_features;
    std::vector<std::unique_ptr<Sketch>> m_sketches;

    std::unique_ptr<Parametric::DependencyGraph> m_dependencyGraph;

    TopoDS_Shape m_combinedShape;
};

} // namespace TubeCAD::Model
```

**Step 3: Viết CMakeLists.txt cho TubeCAD.Model**

```cmake
# libs/TubeCAD.Model/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Model LANGUAGES CXX)

set(MODEL_SOURCES
    src/Sketch/SketchPoint.cpp
    src/Sketch/SketchLine.cpp
    src/Sketch/SketchCircle.cpp
    src/Sketch/SketchArc.cpp
    src/Sketch/Sketch.cpp
    src/Features/TubeFeature.cpp
    src/Documents/PartDocument.cpp
)

set(MODEL_HEADERS
    include/TubeCAD/Model/Sketch/ISketchEntity.h
    include/TubeCAD/Model/Sketch/SketchPoint.h
    include/TubeCAD/Model/Sketch/SketchLine.h
    include/TubeCAD/Model/Sketch/SketchCircle.h
    include/TubeCAD/Model/Sketch/SketchArc.h
    include/TubeCAD/Model/Sketch/Sketch.h
    include/TubeCAD/Model/Features/IFeature.h
    include/TubeCAD/Model/Features/Tube/TubeFeature.h
    include/TubeCAD/Model/Documents/IDocument.h
    include/TubeCAD/Model/Documents/PartDocument.h
)

add_library(TubeCAD.Model STATIC ${MODEL_SOURCES} ${MODEL_HEADERS})

target_include_directories(TubeCAD.Model
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.Model
    PUBLIC
        TubeCAD.Geometry
        TubeCAD.Solver
        TubeCAD.Parametric
        Qt6::Core
)

set_target_properties(TubeCAD.Model PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
)
```

**Step 4: Commit**

```bash
git add libs/TubeCAD.Model/
git commit -m "feat(model): add PartDocument with Sketch and Feature management

- IDocument: Base document interface
- PartDocument: Container for features and sketches
- Dependency graph integration
- STEP/STL export support
- RollCageProject compatibility via tubeFeatures()

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Verification Checklist

### M2: Part Modeling Works

After completing Phase 2, verify:

- [ ] `cmake --build build --target TubeCAD.Model` succeeds
- [ ] Create PartDocument instance
- [ ] Add Sketch with circle profile
- [ ] Add TubeFeature với FromCenterline mode
- [ ] TubeFeature.recompute() produces TopoDS_Shape
- [ ] Shape output matches legacy TubeMember output

### Test Commands

```bash
# Build Model library
cmake --build build --config Release --target TubeCAD.Model

# Run Model tests
ctest --test-dir build -C Release -R "Model" --output-on-failure
```

---

## Next Phase

After completing Phase 2, proceed to `phase-3-viewer-layer.md` for:
- Task 3.1: ViewerWidget (VTK integration)
- Task 3.2: SelectionManager
- Task 3.3: IViewerMode interface
- Task 3.4: TubeDrawingMode (existing workflow)
- Task 3.5: SketchMode (new workflow)
