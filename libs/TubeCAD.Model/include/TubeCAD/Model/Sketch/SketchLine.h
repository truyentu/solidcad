// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchLine.h
#pragma once

#include "ISketchEntity.h"
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

class SketchPoint;

/**
 * @brief 2D Line segment in sketch
 */
class SketchLine : public ISketchEntity {
public:
    SketchLine(Sketch* parent, int id, SketchPoint* start, SketchPoint* end);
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

    // Line-specific
    SketchPoint* startPoint() const { return m_start; }
    SketchPoint* endPoint() const { return m_end; }

    double length() const;
    Geometry::Point3 midpoint() const;

    /**
     * @brief Get direction vector (normalized)
     */
    Geometry::Vector3 direction() const;

    // Solver entity ID
    int solverEntityId() const { return m_solverEntityId; }
    void setSolverEntityId(int id) { m_solverEntityId = id; }

private:
    int m_id;
    Sketch* m_sketch;
    SketchPoint* m_start;
    SketchPoint* m_end;
    bool m_isConstruction = false;
    std::vector<int> m_constraints;
    int m_solverEntityId = -1;
};

} // namespace TubeCAD::Model
