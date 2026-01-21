// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/Sketch.h
#pragma once

#include <TubeCAD/Parametric/IParametricObject.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <QString>
#include <vector>
#include <memory>

// Forward declaration for OCCT
class TopoDS_Wire;
class TopoDS_Face;
class TopoDS_Edge;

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
    explicit Sketch(int id, const Geometry::Plane& plane);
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
    std::vector<ISketchEntity*> entities() const;
    int entityCount() const { return static_cast<int>(m_entities.size()); }

    // === Point Access ===
    std::vector<SketchPoint*> points() const;
    std::vector<SketchLine*> lines() const;
    std::vector<SketchCircle*> circles() const;
    std::vector<SketchArc*> arcs() const;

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
    int addRadiusConstraint(int circleOrArcId, double radius);

    bool removeConstraint(int constraintId);

    // === Solving ===
    bool solve();
    int degreesOfFreedom() const;
    bool isFullyConstrained() const { return degreesOfFreedom() == 0; }

    // === Geometry Output ===

    /**
     * @brief Check if sketch forms a closed profile
     */
    bool isClosed() const;

    /**
     * @brief Convert sketch to TopoDS_Wire
     * @return Wire geometry, or empty wire if conversion fails
     */
    TopoDS_Wire toWire() const;

    /**
     * @brief Convert sketch to TopoDS_Face (requires closed profile)
     * @return Face geometry, or empty face if not closed
     */
    TopoDS_Face toFace() const;

    /**
     * @brief Get list of open endpoints (if any)
     * @return Vector of points that are not connected to two curves
     */
    std::vector<SketchPoint*> openEndpoints() const;

    /**
     * @brief Check if sketch has any self-intersections
     */
    bool hasSelfIntersections() const;

private:
    int m_id;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;

    Geometry::Plane m_plane;
    std::vector<std::unique_ptr<ISketchEntity>> m_entities;
    std::unique_ptr<Solver::SketchSolver> m_solver;

    int m_nextEntityId = 1;
    int m_nextConstraintId = 1;
};

} // namespace TubeCAD::Model
