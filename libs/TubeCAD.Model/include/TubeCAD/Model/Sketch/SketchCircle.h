// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchCircle.h
#pragma once

#include "ISketchEntity.h"
#include <algorithm>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Model {

class SketchPoint;

/**
 * @brief 2D Circle in sketch
 */
class SketchCircle : public ISketchEntity {
public:
    SketchCircle(Sketch* parent, int id, SketchPoint* center, double radius);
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

    void addConstraint(int constraintId) override {
        m_constraints.push_back(constraintId);
    }

    void removeConstraint(int constraintId) override {
        m_constraints.erase(
            std::remove(m_constraints.begin(), m_constraints.end(), constraintId),
            m_constraints.end()
        );
    }

    void boundingBox(Geometry::Point3& min, Geometry::Point3& max) const override;

    // Circle-specific
    SketchPoint* center() const { return m_center; }
    double radius() const { return m_radius; }
    void setRadius(double r) { m_radius = r; }

    double circumference() const { return 2.0 * M_PI * m_radius; }
    double area() const { return M_PI * m_radius * m_radius; }

    // Solver entity ID
    int solverEntityId() const { return m_solverEntityId; }
    void setSolverEntityId(int id) { m_solverEntityId = id; }

private:
    int m_id;
    Sketch* m_sketch;
    SketchPoint* m_center;
    double m_radius;
    bool m_isConstruction = false;
    std::vector<int> m_constraints;
    int m_solverEntityId = -1;
};

} // namespace TubeCAD::Model
