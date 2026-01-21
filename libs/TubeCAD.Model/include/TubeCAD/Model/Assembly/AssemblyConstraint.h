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
    int componentId = 0;
    QString entityType;  // "Face", "Edge", "Vertex", "Axis", "Point"
    int entityIndex = 0; // Index within component's shape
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
 * @brief Parallel constraint - two planes/lines are parallel
 */
class ParallelConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Parallel; }
    QString typeName() const override { return "Parallel"; }
    bool isSatisfied(double tolerance = 1e-6) const override;
};

/**
 * @brief Perpendicular constraint - two planes/lines are perpendicular
 */
class PerpendicularConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Perpendicular; }
    QString typeName() const override { return "Perpendicular"; }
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
