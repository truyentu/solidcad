// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchPoint.h
#pragma once

#include "ISketchEntity.h"
#include <TubeCAD/Geometry/Math/Point3.h>
#include <algorithm>

namespace TubeCAD::Model {

/**
 * @brief 2D Point in sketch
 */
class SketchPoint : public ISketchEntity {
public:
    SketchPoint(Sketch* parent, int id, double x, double y);
    ~SketchPoint() override = default;

    // ISketchEntity
    int id() const override { return m_id; }
    SketchEntityType type() const override { return SketchEntityType::Point; }
    QString typeName() const override { return "SketchPoint"; }
    Sketch* sketch() const override { return m_sketch; }
    bool isConstruction() const override { return m_isConstruction; }
    void setConstruction(bool c) override { m_isConstruction = c; }
    bool isFullyConstrained() const override { return m_constraints.size() >= 2; }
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

    // Point-specific
    double x() const { return m_x; }
    double y() const { return m_y; }
    void setX(double x) { m_x = x; }
    void setY(double y) { m_y = y; }
    void setPosition(double x, double y) { m_x = x; m_y = y; }

    Geometry::Point3 position() const { return Geometry::Point3(m_x, m_y, 0); }

    // Solver entity ID (for constraint solver integration)
    int solverEntityId() const { return m_solverEntityId; }
    void setSolverEntityId(int id) { m_solverEntityId = id; }

private:
    int m_id;
    Sketch* m_sketch;
    double m_x, m_y;
    bool m_isConstruction = false;
    std::vector<int> m_constraints;
    int m_solverEntityId = -1;
};

} // namespace TubeCAD::Model
