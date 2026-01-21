// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchArc.h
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
 * @brief 2D Arc in sketch
 */
class SketchArc : public ISketchEntity {
public:
    SketchArc(Sketch* parent, int id, SketchPoint* center,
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

    // Arc-specific
    SketchPoint* center() const { return m_center; }
    SketchPoint* startPoint() const { return m_start; }
    SketchPoint* endPoint() const { return m_end; }

    double radius() const;
    double startAngle() const;
    double endAngle() const;
    double sweepAngle() const;
    double arcLength() const;

    // Solver entity ID
    int solverEntityId() const { return m_solverEntityId; }
    void setSolverEntityId(int id) { m_solverEntityId = id; }

private:
    int m_id;
    Sketch* m_sketch;
    SketchPoint* m_center;
    SketchPoint* m_start;
    SketchPoint* m_end;
    bool m_isConstruction = false;
    std::vector<int> m_constraints;
    int m_solverEntityId = -1;
};

} // namespace TubeCAD::Model
