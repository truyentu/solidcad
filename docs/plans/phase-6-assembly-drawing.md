# Phase 6: Assembly & Drawing

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this phase.
>
> Read `00-MASTER-PLAN.md` for context. This file contains only Phase 6 tasks.

**Goal:** Implement AssemblyDocument, Assembly Constraints, và DrawingDocument.

**Dependencies:** Phase 5 complete (Full application working)

**Milestone M5:** Create Assembly with 2 Parts, mate constraints work, Drawing export works

---

## Task 6.1: Implement AssemblyDocument

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/AssemblyDocument.h`
- Create: `libs/TubeCAD.Model/src/Documents/AssemblyDocument.cpp`

**Key features:**
- Insert parts (PartDocument references)
- Component positioning
- Assembly constraints (Coincident, Concentric, etc.)

**Step 1: Viết AssemblyComponent struct**

```cpp
/**
 * @brief Represents a component in an assembly
 */
struct AssemblyComponent {
    int id;
    QString name;
    QString partPath;           // Path to PartDocument
    PartDocument* partDocument; // Loaded document (may be null if not loaded)
    Geometry::Matrix4 transform; // Position/orientation in assembly
    bool isFixed = false;       // If true, component cannot be moved by solver
    bool isSuppressed = false;
};
```

**Step 2: Viết AssemblyDocument.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/AssemblyDocument.h
#pragma once

#include "IDocument.h"
#include <TubeCAD/Geometry/Math/Matrix4.h>
#include <vector>
#include <memory>

namespace TubeCAD::Model {

class PartDocument;
class AssemblyConstraint;

/**
 * @brief Assembly document - contains positioned parts and constraints
 */
class AssemblyDocument : public IDocument {
    Q_OBJECT

public:
    explicit AssemblyDocument(QObject* parent = nullptr);
    ~AssemblyDocument() override;

    // === IDocument ===
    DocumentType type() const override { return DocumentType::Assembly; }
    QString typeName() const override { return "Assembly"; }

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

    // === Component Management ===
    int insertPart(const QString& partPath,
                   const Geometry::Matrix4& transform = Geometry::Matrix4::identity());
    bool removeComponent(int componentId);
    AssemblyComponent* component(int id);
    const AssemblyComponent* component(int id) const;
    std::vector<AssemblyComponent>& components() { return m_components; }
    const std::vector<AssemblyComponent>& components() const { return m_components; }
    void moveComponent(int componentId, const Geometry::Matrix4& transform);
    void setComponentFixed(int componentId, bool fixed);

    // === Constraints ===
    int addConstraint(std::unique_ptr<AssemblyConstraint> constraint);
    bool removeConstraint(int constraintId);
    const std::vector<std::unique_ptr<AssemblyConstraint>>& constraints() const { return m_constraints; }
    bool solveConstraints();

    // === Combined Shape ===
    const TopoDS_Shape& shape() const { return m_combinedShape; }
    void rebuildShape();

signals:
    void componentAdded(int componentId);
    void componentRemoved(int componentId);
    void componentMoved(int componentId);
    void constraintAdded(int constraintId);
    void constraintRemoved(int constraintId);
    void solveCompleted(bool success);

private:
    QString m_name;
    QString m_filePath;
    bool m_isModified = false;

    std::vector<AssemblyComponent> m_components;
    std::vector<std::unique_ptr<AssemblyConstraint>> m_constraints;

    TopoDS_Shape m_combinedShape;

    int m_nextComponentId = 1;
    int m_nextConstraintId = 1;
};

} // namespace TubeCAD::Model
```

**Step 3: Commit**

```bash
git add libs/TubeCAD.Model/include/TubeCAD/Model/Documents/AssemblyDocument.h
git commit -m "feat(model): add AssemblyDocument

- Component management with transforms
- Constraint system
- Combined shape for visualization

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 6.2: Implement Assembly Constraints

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Assembly/AssemblyConstraint.h`
- Create: `libs/TubeCAD.Model/src/Assembly/AssemblyConstraint.cpp`

**Constraint types:**
- Coincident (point-point, point-plane)
- Concentric (axis-axis)
- Parallel
- Perpendicular
- Distance
- Angle

**Step 1: Viết AssemblyConstraint.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Assembly/AssemblyConstraint.h
#pragma once

#include <QString>

namespace TubeCAD::Model {

/**
 * @brief Types of assembly constraints
 */
enum class ConstraintType {
    Coincident,     // Two points are at same location
    Concentric,     // Two axes are colinear
    Parallel,       // Two planes/lines are parallel
    Perpendicular,  // Two planes/lines are perpendicular
    Distance,       // Distance between entities
    Angle           // Angle between entities
};

/**
 * @brief Reference to an entity in a component
 */
struct EntityReference {
    int componentId;
    QString entityType;  // "Face", "Edge", "Vertex", "Axis", "Point"
    int entityIndex;     // Index within component's shape
};

/**
 * @brief Base class for assembly constraints
 */
class AssemblyConstraint {
public:
    virtual ~AssemblyConstraint() = default;

    int id() const { return m_id; }
    void setId(int id) { m_id = id; }

    QString name() const { return m_name; }
    void setName(const QString& name) { m_name = name; }

    virtual ConstraintType type() const = 0;
    virtual QString typeName() const = 0;

    EntityReference entity1() const { return m_entity1; }
    void setEntity1(const EntityReference& ref) { m_entity1 = ref; }

    EntityReference entity2() const { return m_entity2; }
    void setEntity2(const EntityReference& ref) { m_entity2 = ref; }

    virtual bool isSatisfied(double tolerance = 1e-6) const = 0;

    bool isSuppressed() const { return m_suppressed; }
    void setSuppressed(bool suppressed) { m_suppressed = suppressed; }

protected:
    int m_id = 0;
    QString m_name;
    EntityReference m_entity1;
    EntityReference m_entity2;
    bool m_suppressed = false;
};

/**
 * @brief Coincident constraint - two points at same location
 */
class CoincidentConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Coincident; }
    QString typeName() const override { return "Coincident"; }
    bool isSatisfied(double tolerance = 1e-6) const override;
};

/**
 * @brief Concentric constraint - two axes are colinear
 */
class ConcentricConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Concentric; }
    QString typeName() const override { return "Concentric"; }
    bool isSatisfied(double tolerance = 1e-6) const override;
};

/**
 * @brief Distance constraint
 */
class DistanceConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Distance; }
    QString typeName() const override { return "Distance"; }
    bool isSatisfied(double tolerance = 1e-6) const override;

    double distance() const { return m_distance; }
    void setDistance(double d) { m_distance = d; }

private:
    double m_distance = 0.0;
};

/**
 * @brief Angle constraint
 */
class AngleConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Angle; }
    QString typeName() const override { return "Angle"; }
    bool isSatisfied(double tolerance = 1e-6) const override;

    double angle() const { return m_angle; }  // In degrees
    void setAngle(double a) { m_angle = a; }

private:
    double m_angle = 0.0;
};

} // namespace TubeCAD::Model
```

**Step 2: Commit**

```bash
git add libs/TubeCAD.Model/include/TubeCAD/Model/Assembly/
git commit -m "feat(model): add AssemblyConstraint types

- Coincident, Concentric constraints
- Distance, Angle constraints
- Entity reference system

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 6.3: Implement DrawingDocument

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/DrawingDocument.h`
- Create: `libs/TubeCAD.Model/src/Documents/DrawingDocument.cpp`

**Step 1: Viết DrawingDocument.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/DrawingDocument.h
#pragma once

#include "IDocument.h"
#include <vector>
#include <memory>

namespace TubeCAD::Model {

class DrawingView;
class Annotation;
class PartDocument;
class AssemblyDocument;

/**
 * @brief Drawing sheet size
 */
enum class SheetSize {
    A4,         // 210 x 297 mm
    A3,         // 297 x 420 mm
    A2,         // 420 x 594 mm
    A1,         // 594 x 841 mm
    A0,         // 841 x 1189 mm
    Custom
};

/**
 * @brief Drawing document - 2D views of parts/assemblies
 */
class DrawingDocument : public IDocument {
    Q_OBJECT

public:
    explicit DrawingDocument(QObject* parent = nullptr);
    ~DrawingDocument() override;

    // === IDocument ===
    DocumentType type() const override { return DocumentType::Drawing; }
    QString typeName() const override { return "Drawing"; }

    QString name() const override { return m_name; }
    void setName(const QString& name) override;

    QString filePath() const override { return m_filePath; }
    void setFilePath(const QString& path) override { m_filePath = path; }

    bool isModified() const override { return m_isModified; }
    void setModified(bool modified) override;

    bool save() override;
    bool saveAs(const QString& path) override;
    bool load(const QString& path) override;

    bool exportSTEP(const QString& path) const override { return false; }
    bool exportSTL(const QString& path) const override { return false; }

    bool exportPDF(const QString& path) const;
    bool exportDXF(const QString& path) const;

    // === Sheet Settings ===
    SheetSize sheetSize() const { return m_sheetSize; }
    void setSheetSize(SheetSize size);

    double sheetWidth() const { return m_sheetWidth; }
    double sheetHeight() const { return m_sheetHeight; }
    void setCustomSheetSize(double width, double height);

    double scale() const { return m_scale; }
    void setScale(double scale);

    // === Views ===
    DrawingView* addView(IDocument* sourceDocument, const QString& viewType);
    bool removeView(int viewId);
    const std::vector<std::unique_ptr<DrawingView>>& views() const { return m_views; }

    // === Annotations ===
    Annotation* addAnnotation(std::unique_ptr<Annotation> annotation);
    const std::vector<std::unique_ptr<Annotation>>& annotations() const { return m_annotations; }

signals:
    void viewAdded(int viewId);
    void viewRemoved(int viewId);
    void annotationAdded(int annotationId);

private:
    QString m_name;
    QString m_filePath;
    bool m_isModified = false;

    SheetSize m_sheetSize = SheetSize::A3;
    double m_sheetWidth = 420.0;   // mm
    double m_sheetHeight = 297.0;  // mm
    double m_scale = 1.0;

    std::vector<std::unique_ptr<DrawingView>> m_views;
    std::vector<std::unique_ptr<Annotation>> m_annotations;
};

} // namespace TubeCAD::Model
```

**Step 2: Commit**

```bash
git add libs/TubeCAD.Model/include/TubeCAD/Model/Documents/DrawingDocument.h
git commit -m "feat(model): add DrawingDocument

- Sheet size support (A0-A4, custom)
- Multiple views per document
- Annotation system
- PDF/DXF export

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 6.4: Implement DrawingView

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/DrawingView.h`
- Create: `libs/TubeCAD.Model/src/Drawing/DrawingView.cpp`

**Step 1: Viết DrawingView.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/DrawingView.h
#pragma once

#include <QString>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Plane.h>

namespace TubeCAD::Model {

class IDocument;

/**
 * @brief Types of drawing views
 */
enum class ViewType {
    Front,
    Back,
    Left,
    Right,
    Top,
    Bottom,
    Isometric,
    Section,    // Cross-section view
    Detail      // Detailed view of a region
};

/**
 * @brief A 2D view in a drawing
 */
class DrawingView {
public:
    DrawingView(IDocument* source, ViewType type);

    int id() const { return m_id; }
    void setId(int id) { m_id = id; }

    QString name() const { return m_name; }
    void setName(const QString& name) { m_name = name; }

    ViewType viewType() const { return m_viewType; }
    IDocument* sourceDocument() const { return m_source; }

    // Position on sheet (mm from bottom-left)
    double positionX() const { return m_posX; }
    double positionY() const { return m_posY; }
    void setPosition(double x, double y);

    // View scale (relative to sheet scale)
    double scale() const { return m_scale; }
    void setScale(double scale);

    // View rotation (degrees)
    double rotation() const { return m_rotation; }
    void setRotation(double degrees);

    // Show hidden lines
    bool showHiddenLines() const { return m_showHiddenLines; }
    void setShowHiddenLines(bool show);

    // Rebuild the view geometry
    void rebuild();

    // Section view settings
    Geometry::Plane sectionPlane() const { return m_sectionPlane; }
    void setSectionPlane(const Geometry::Plane& plane);

private:
    int m_id = 0;
    QString m_name;
    ViewType m_viewType;
    IDocument* m_source;

    double m_posX = 0.0;
    double m_posY = 0.0;
    double m_scale = 1.0;
    double m_rotation = 0.0;
    bool m_showHiddenLines = true;

    Geometry::Plane m_sectionPlane;
};

} // namespace TubeCAD::Model
```

**Step 2: Commit**

```bash
git add libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/
git commit -m "feat(model): add DrawingView

- Standard views (Front, Back, etc.)
- Section and Detail views
- Position, scale, rotation
- Hidden lines toggle

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 6.5: Implement BOM and Annotations

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/Annotation.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/BOM.h`

**Step 1: Viết Annotation.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/Annotation.h
#pragma once

#include <QString>
#include <TubeCAD/Geometry/Math/Point3.h>

namespace TubeCAD::Model {

/**
 * @brief Types of annotations
 */
enum class AnnotationType {
    Dimension,      // Linear, radial, angular dimensions
    Note,           // Text note
    Leader,         // Leader with text
    BalloonNote,    // Numbered balloon for BOM reference
    CenterMark,     // Center mark for holes
    Weld,           // Weld symbol
    SurfaceFinish   // Surface finish symbol
};

/**
 * @brief Base class for annotations
 */
class Annotation {
public:
    virtual ~Annotation() = default;

    int id() const { return m_id; }
    void setId(int id) { m_id = id; }

    virtual AnnotationType type() const = 0;
    virtual QString typeName() const = 0;

    // Position on sheet
    double x() const { return m_x; }
    double y() const { return m_y; }
    void setPosition(double x, double y) { m_x = x; m_y = y; }

protected:
    int m_id = 0;
    double m_x = 0.0;
    double m_y = 0.0;
};

/**
 * @brief Dimension annotation
 */
class DimensionAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::Dimension; }
    QString typeName() const override { return "Dimension"; }

    enum class DimensionType { Linear, Radial, Angular };

    DimensionType dimensionType() const { return m_dimType; }
    void setDimensionType(DimensionType type) { m_dimType = type; }

    double value() const { return m_value; }
    void setValue(double v) { m_value = v; }

    QString text() const { return m_text; }
    void setText(const QString& t) { m_text = t; }

private:
    DimensionType m_dimType = DimensionType::Linear;
    double m_value = 0.0;
    QString m_text;
};

/**
 * @brief Text note annotation
 */
class NoteAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::Note; }
    QString typeName() const override { return "Note"; }

    QString text() const { return m_text; }
    void setText(const QString& t) { m_text = t; }

    double fontSize() const { return m_fontSize; }
    void setFontSize(double size) { m_fontSize = size; }

private:
    QString m_text;
    double m_fontSize = 3.5;  // mm
};

/**
 * @brief Balloon note for BOM reference
 */
class BalloonAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::BalloonNote; }
    QString typeName() const override { return "Balloon"; }

    int itemNumber() const { return m_itemNumber; }
    void setItemNumber(int n) { m_itemNumber = n; }

    // Leader line end point (attached to geometry)
    double leaderX() const { return m_leaderX; }
    double leaderY() const { return m_leaderY; }
    void setLeaderEnd(double x, double y) { m_leaderX = x; m_leaderY = y; }

private:
    int m_itemNumber = 1;
    double m_leaderX = 0.0;
    double m_leaderY = 0.0;
};

} // namespace TubeCAD::Model
```

**Step 2: Viết BOM.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/BOM.h
#pragma once

#include <QString>
#include <vector>

namespace TubeCAD::Model {

class AssemblyDocument;
class PartDocument;

/**
 * @brief Bill of Materials entry
 */
struct BOMEntry {
    int itemNumber;
    QString partNumber;
    QString description;
    int quantity;
    QString material;
    double weight;      // kg
    QString notes;
};

/**
 * @brief Bill of Materials generator
 */
class BOMGenerator {
public:
    /**
     * @brief Generate BOM from assembly
     */
    static std::vector<BOMEntry> generateFromAssembly(AssemblyDocument* assembly);

    /**
     * @brief Generate BOM from part (tube list)
     */
    static std::vector<BOMEntry> generateFromPart(PartDocument* part);

    /**
     * @brief Export BOM to CSV
     */
    static bool exportToCSV(const std::vector<BOMEntry>& bom, const QString& path);

    /**
     * @brief Export BOM to Excel (XLSX)
     */
    static bool exportToExcel(const std::vector<BOMEntry>& bom, const QString& path);
};

} // namespace TubeCAD::Model
```

**Step 3: Commit**

```bash
git add libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/
git commit -m "feat(model): add Annotations and BOM

- Dimension, Note, Balloon annotations
- BOM generator from assembly/part
- CSV/Excel export

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Verification Checklist

### M5: Assembly Support

After completing Phase 6, verify:

- [ ] Create Assembly with 2 Parts
- [ ] Move components independently
- [ ] Add Coincident constraint
- [ ] Solve constraints updates positions
- [ ] Export assembly to STEP
- [ ] Create Drawing with Front view
- [ ] Add dimension annotation
- [ ] Export Drawing to PDF
- [ ] Generate BOM from assembly

### Test Commands

```bash
# Build all
cmake --build build --config Release

# Run integration tests
ctest --test-dir build -C Release -R "Integration" --output-on-failure
```

---

## Summary

After completing all 6 phases:

| Phase | Status | Description |
|-------|--------|-------------|
| 0 | - | Migration strategy, feature flags |
| 1 | - | Foundation: Geometry, Solver, Parametric |
| 2 | - | Model: Sketch, Features, PartDocument |
| 3 | - | Viewer: ViewerWidget, Selection, Modes |
| 4 | - | UI: Panels, Toolbars |
| 5 | - | App: MainWindow, DocumentManager |
| 6 | - | Assembly, Drawing, BOM |

**TubeCAD 2.0 is complete!**
